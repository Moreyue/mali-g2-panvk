/* vsnapdrv: a stand-in "custom driver" for TOTKDroid. adrenotools loads a custom driver as the
 * Vulkan HAL under the system loader, so this exports HMI and hands open() to the vendor HAL
 * (/vendor/lib64/hw/vulkan.mali.so): the game then runs on the vendor driver with this library in
 * the process. A thread snapshots the process's /dev/mali mappings from inside (device memory is
 * not readable through /proc/<pid>/mem from outside) into /data/data/<app>/files/vsnap as
 * s<N>-maps.jsonl + s<N>-map-<i>.bin (csdecode input) + s<N>-process-maps.txt, then s<N>-done.
 * Defaults: first snapshot 70 s after load, one snapshot, 2 GiB budget, mappings capped at 4 MiB
 * and to their committed pages (kbase MEM_QUERY). Measurement tool, not shipped.
 *
 * chain225 (2026-12-14): the game ran on the vendor driver through it, but the signal-handler
 * copy stalled after ~21 mappings; the copy now goes through write() (see write_region).
 * Build: build.sh (NDK r29, in WSL); install as drv/<tag>/libvulkan_panfrost.so for totkbench.sh.
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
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

/* Copy a mapping by write()ing it straight to the output file: the kernel's copy_from_user faults
 * the pages in through the mapping's own fault handler and returns EFAULT for an unreadable page,
 * so no SIGSEGV/SIGBUS handler is needed. (The previous version installed one process-wide; the
 * game's own fault-driven threads then landed in it and siglongjmp'd onto this thread's stack,
 * which is the likely cause of the chain225 stall.) Returns the number of unreadable pages,
 * written as zeros. */
static unsigned write_region(int fd, const char *src, size_t size)
{
   static const char zero[4096];
   unsigned bad = 0;
   size_t off = 0;
   while (off < size) {
      ssize_t n = write(fd, src + off, size - off);
      if (n > 0) {
         off += n;
         continue;
      }
      if (n < 0 && errno == EINTR)
         continue;
      if (n < 0 && errno != EFAULT)
         break;
      size_t len = size - off < 4096 ? size - off : 4096;
      n = write(fd, src + off, len);
      if (n <= 0) {
         if (write(fd, zero, len) != (ssize_t)len)
            break;
         bad++;
         n = len;
      }
      off += n;
   }
   return bad;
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

struct gmap {
   unsigned long start, end, offset;
   char perm[5];
};
static struct gmap gmaps[8192];

static char dir[512];
static size_t cap = 4u << 20;
/* CS rings first (vendor rings are 0x11000 mappings: 64 KiB ring + 4 KiB), with an
 * s<N>-rings-done marker, then every other mapping. Each mapping is logged before it is read,
 * and the metadata is flushed after it, so a stall names the mapping that caused it. */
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
   unsigned count = 0;
   while (fgets(line, sizeof(line), maps)) {
      if (pm)
         fputs(line, pm);
      struct gmap *g = &gmaps[count];
      if (count < 8192 && strstr(line, "/dev/mali") &&
          sscanf(line, "%lx-%lx %4s %lx", &g->start, &g->end, g->perm, &g->offset) == 4 &&
          g->end > g->start && g->perm[0] == 'r')
         count++;
   }
   fclose(maps);
   if (pm)
      fclose(pm);
   LOG("snapshot %u: %u readable /dev/mali mappings", idx, count);
   unsigned map = 0, bad_total = 0;
   size_t total = 0;
   for (int pass = 0; pass < 2; pass++) {
      for (unsigned i = 0; i < count && budget; i++) {
         struct gmap *g = &gmaps[i];
         size_t size = g->end - g->start;
         if ((size == 0x11000) != (pass == 0))
            continue;
         uint64_t q[2] = {g->offset, 1}; /* KBASE_IOCTL_MEM_QUERY, COMMIT_SIZE */
         if (gpu_fd >= 0 && ioctl(gpu_fd, (int)_IOWR(0x80, 6, q), q) == 0 && q[0] < size / 4096)
            size = q[0] * 4096;
         if (size > cap)
            size = cap;
         if (size > budget)
            size = budget;
         if (!size)
            continue;
         LOG("map %u: %lx-%lx off %lx, %zu bytes", map, g->start, g->end, g->offset, size);
         snprintf(path, sizeof(path), "%s/s%u-map-%u.bin", dir, idx, map);
         int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
         if (fd < 0)
            break;
         unsigned bad = write_region(fd, (const char *)g->start, size);
         close(fd);
         fprintf(meta,
                 "{\"index\":%u,\"start\":\"0x%lx\",\"end\":\"0x%lx\",\"offset\":\"0x%lx\","
                 "\"permissions\":\"%s\",\"requested\":%zu,\"copied\":%zu,\"errno\":0,"
                 "\"bad_pages\":%u}\n",
                 map, g->start, g->end, g->offset, g->perm, size, size, bad);
         fflush(meta);
         budget -= size;
         total += size;
         bad_total += bad;
         map++;
      }
      if (pass == 0) {
         LOG("snapshot %u: %u rings", idx, map);
         snprintf(path, sizeof(path), "%s/s%u-rings-done", dir, idx);
         FILE *dn = fopen(path, "w");
         if (dn)
            fclose(dn);
      }
   }
   fclose(meta);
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
