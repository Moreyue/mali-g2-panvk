/* vsnapdrv: a stand-in "custom driver" for TOTKDroid. adrenotools loads a custom driver as the
 * Vulkan HAL under the system loader, so this exports HMI and hands open() to the vendor HAL
 * (/vendor/lib64/hw/vulkan.mali.so): the game then runs on the vendor driver with this library in
 * the process. A thread snapshots the process's /dev/mali mappings from inside (device memory is
 * not readable through /proc/<pid>/mem from outside) into /data/data/<app>/files/vsnap as
 * s<N>-maps.jsonl + s<N>-map-<i>.bin (csdecode input) + s<N>-process-maps.txt, then s<N>-done.
 * Defaults: first snapshot 70 s after load, one snapshot, 2 GiB budget, mappings capped at 4 MiB
 * and to their committed pages (kbase MEM_QUERY). Measurement tool, not shipped.
 *
 * Status (2026-12-14, chain225): the game runs on the vendor driver through it, but the snapshot
 * stalls after ~21 mappings (a read of some mapping blocks). Next: snapshot only the 0x11000
 * ring mappings and the regions they reference, or filter mappings before reading.
 * Build: build.sh (NDK r29, in WSL); install as drv/<tag>/libvulkan_panfrost.so for totkbench.sh.
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>
#include <android/log.h>

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "vsnapdrv", __VA_ARGS__)
#include <hardware/hwvulkan.h>
#include <android/dlext.h>

/* adrenotools loads a custom driver as the Vulkan HAL under the system loader, so this exports
 * HMI and hands open() to the vendor HAL's. */
struct android_namespace_t *android_get_exported_namespace(const char *);
static const hwvulkan_module_t *vendor_hmi;
static void *open_vendor(void)
{
   const char *path = "/vendor/lib64/hw/vulkan.mali.so";
   void *lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
   if (!lib) {
      LOG("dlopen %s: %s", path, dlerror());
      void *dl = dlopen("libdl_android.so", RTLD_NOW);
      struct android_namespace_t *(*gen)(const char *) =
         dl ? (void *)dlsym(dl, "android_get_exported_namespace") : NULL;
      struct android_namespace_t *ns = gen ? gen("sphal") : NULL;
      if (ns) {
         android_dlextinfo info = {.flags = ANDROID_DLEXT_USE_NAMESPACE, .library_namespace = ns};
         lib = android_dlopen_ext(path, RTLD_NOW | RTLD_LOCAL, &info);
      }
      LOG("sphal ns %p -> %p (%s)", (void *)ns, lib, lib ? "" : dlerror());
   }
   return lib;
}
static int hmi_open(const struct hw_module_t *module, const char *id, struct hw_device_t **device)
{
   (void)module;
   if (!vendor_hmi) {
      void *lib = open_vendor();
      vendor_hmi = lib ? dlsym(lib, HAL_MODULE_INFO_SYM_AS_STR) : NULL;
   }
   LOG("open %s, vendor HMI %p", id, (void *)vendor_hmi);
   if (!vendor_hmi)
      return -ENOENT;
   return vendor_hmi->common.methods->open(&vendor_hmi->common, id, device);
}
static struct hw_module_methods_t hmi_methods = {.open = hmi_open};
__attribute__((visibility("default"))) hwvulkan_module_t HAL_MODULE_INFO_SYM = {
   .common = {
      .tag = HARDWARE_MODULE_TAG,
      .module_api_version = HWVULKAN_MODULE_API_VERSION_0_1,
      .hal_api_version = HARDWARE_HAL_API_VERSION,
      .id = HWVULKAN_HARDWARE_MODULE_ID,
      .name = "vsnapdrv",
      .author = "mali-g2-project",
      .methods = &hmi_methods,
   },
};

static sigjmp_buf copy_jmp;
static volatile sig_atomic_t copy_active;
static void copy_fault(int sig, siginfo_t *info, void *ctx)
{
   (void)sig; (void)info; (void)ctx;
   if (copy_active)
      siglongjmp(copy_jmp, 1);
   signal(sig, SIG_DFL);
   raise(sig);
}
static int guarded_copy(void *dst, const void *src, size_t size)
{
   if (sigsetjmp(copy_jmp, 1)) {
      copy_active = 0;
      memset(dst, 0, size);
      return 0;
   }
   copy_active = 1;
   const volatile uint64_t *in = src;
   uint64_t *out = dst;
   for (size_t i = 0; i < size / 8; i++)
      out[i] = in[i];
   copy_active = 0;
   return 1;
}

static int find_gpu_fd(void)
{
   DIR *d = opendir("/proc/self/fd");
   if (!d)
      return -1;
   struct dirent *e;
   char p[64], t[256];
   int fd = -1;
   while ((e = readdir(d))) {
      snprintf(p, sizeof(p), "/proc/self/fd/%s", e->d_name);
      ssize_t n = readlink(p, t, sizeof(t) - 1);
      if (n > 0) {
         t[n] = 0;
         if (strstr(t, "/dev/mali")) {
            fd = atoi(e->d_name);
            break;
         }
      }
   }
   closedir(d);
   return fd;
}

static char dir[512];
static size_t cap = 4u << 20;
static void snapshot(unsigned idx, size_t budget)
{
   int gpu_fd = find_gpu_fd();
   FILE *maps = fopen("/proc/self/maps", "r");
   char path[700], line[4096];
   snprintf(path, sizeof(path), "%s/s%u-maps.jsonl", dir, idx);
   FILE *meta = fopen(path, "w");
   snprintf(path, sizeof(path), "%s/s%u-process-maps.txt", dir, idx);
   FILE *pm = fopen(path, "w");
   if (!maps || !meta) {
      LOG("open failed %d", errno);
      return;
   }
   struct sigaction act = {0}, ob, os;
   act.sa_sigaction = copy_fault;
   act.sa_flags = SA_SIGINFO | SA_NODEFER;
   sigemptyset(&act.sa_mask);
   unsigned map = 0, bad_total = 0;
   size_t total = 0;
   while (budget && fgets(line, sizeof(line), maps)) {
      if (pm)
         fputs(line, pm);
      if (!strstr(line, "/dev/mali"))
         continue;
      unsigned long start, end, offset;
      char perm[5] = {0};
      if (sscanf(line, "%lx-%lx %4s %lx", &start, &end, perm, &offset) != 4 || end <= start ||
          perm[0] != 'r')
         continue;
      size_t size = end - start;
      uint64_t q[2] = {offset, 1}; /* KBASE_IOCTL_MEM_QUERY, COMMIT_SIZE */
      if (gpu_fd >= 0 && ioctl(gpu_fd, (int)_IOWR(0x80, 6, q), q) == 0 && q[0] < size / 4096)
         size = q[0] * 4096;
      if (size > cap)
         size = cap;
      if (size > budget)
         size = budget;
      if (!size)
         continue;
      char *copy = malloc(size);
      if (!copy)
         break;
      unsigned bad = 0;
      sigaction(SIGBUS, &act, &ob);
      sigaction(SIGSEGV, &act, &os);
      if (!guarded_copy(copy, (const char *)start, size))
         for (size_t pg = 0; pg < size; pg += 4096)
            if (!guarded_copy(copy + pg, (const char *)start + pg,
                              size - pg < 4096 ? size - pg : 4096))
               bad++;
      sigaction(SIGBUS, &ob, NULL);
      sigaction(SIGSEGV, &os, NULL);
      fprintf(meta,
              "{\"index\":%u,\"start\":\"0x%lx\",\"end\":\"0x%lx\",\"offset\":\"0x%lx\","
              "\"permissions\":\"%s\",\"requested\":%zu,\"copied\":%zu,\"errno\":0,"
              "\"bad_pages\":%u}\n",
              map, start, end, offset, perm, size, size, bad);
      snprintf(path, sizeof(path), "%s/s%u-map-%u.bin", dir, idx, map);
      FILE *o = fopen(path, "wb");
      if (o) {
         fwrite(copy, 1, size, o);
         fclose(o);
      }
      free(copy);
      budget -= size;
      total += size;
      bad_total += bad;
      map++;
   }
   if (pm)
      fclose(pm);
   fclose(meta);
   fclose(maps);
   LOG("snapshot %u: %u maps, %zu bytes, %u bad pages, gpu fd %d", idx, map, total, bad_total,
       gpu_fd);
   snprintf(path, sizeof(path), "%s/s%u-done", dir, idx);
   FILE *dn = fopen(path, "w");
   if (dn)
      fclose(dn);
}

static unsigned envu(const char *n, unsigned d)
{
   const char *v = getenv(n);
   return v && *v ? (unsigned)strtoul(v, NULL, 0) : d;
}

static void *snap_thread(void *arg)
{
   (void)arg;
   unsigned t0 = envu("VSNAP_T0", 70), dt = envu("VSNAP_DT", 2), n = envu("VSNAP_N", 1);
   size_t mb = envu("VSNAP_MB", 2048);
   sleep(t0);
   for (unsigned i = 0; i < n; i++) {
      snapshot(i, mb << 20);
      if (i + 1 < n)
         sleep(dt);
   }
   return NULL;
}

__attribute__((constructor)) static void init(void)
{
   const char *ext = "/data/data/com.totkrecompandroid/files/vsnap";
   snprintf(dir, sizeof(dir), "%s", ext);
   mkdir(dir, 0777);
   pthread_t t;
   pthread_attr_t a;
   pthread_attr_init(&a);
   pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
   pthread_create(&t, &a, snap_thread, NULL);
   LOG("loaded, snapshots to %s", dir);
}
