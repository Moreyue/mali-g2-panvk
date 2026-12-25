/* A stand-in for /dev/mali0 and /dev/dma_heap, preloaded into an arm64 Linux process, usually under qemu-user:
 * the glibc driver finds a Mali-G2-Ultra-NX (v15) and creates devices, compiles pipelines, records and presents with
 * no tablet around. Nothing is executed: a kicked ring only has its SYNC_ADD64s carried out, so every submission is
 * done at once and draws nothing. What it cannot show: whether the real kernel takes a request, and any pixel.
 *
 * FAKEKBASE_LOG=1 prints the dma-buf and unknown requests. FAKEKBASE_NO_SYNC_FILE=1: a kernel without the dma-buf
 * sync file ioctls (before 6.0). FAKEKBASE_LINK=1: /proc/self/fd names the node /dev/mali0, as outside proot.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <execinfo.h>
#include <fcntl.h>
#include <linux/memfd.h>
#include <poll.h>
#include <pthread.h>
#include <stdarg.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>
#include <unistd.h>

#define MALI_RDEV makedev(10, 123)
#define NR(op)    ((op) & 0xff)
#define TYPE(op)  (((op) >> 8) & 0xff)

enum kind { NONE, MALI, HEAP };

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
/* By inode, so a dup() of the descriptor is still known. */
static struct { ino_t ino; dev_t dev; enum kind kind; } nodes[256];
static unsigned nr_nodes;
/* Buffers imported and not mapped yet, by the cookie the driver maps. */
static struct { uint64_t cookie; int fd; } imports[1024];
/* The one alias made and not mapped yet: a buffer several times in a row. */
static struct { uint64_t cookie, va, size, count; } alias;
/* What is mapped where: a driver maps a buffer once more by its GPU address, which is where it was mapped first. */
static struct { uint64_t va, len, off; int fd; } anchors[1 << 16];
static unsigned nr_anchors;
static struct { uint64_t va, *out; volatile uint64_t *in; uint64_t size, done; } rings[256];
static unsigned nr_rings;
static uint64_t next_cookie = 1ull << 30, next_exec = 0x7f00001000ull;

static int
logging(void)
{
   static int on = -1;
   if (on < 0)
      on = getenv("FAKEKBASE_LOG") != NULL;
   return on;
}
#define LOG(...) do { if (logging()) { fprintf(stderr, "fakekbase: " __VA_ARGS__); fputc('\n', stderr); } } while (0)

static int
real_ioctl(int fd, unsigned long op, void *arg)
{
   return syscall(SYS_ioctl, fd, op, arg);
}

static enum kind
kind_of(int fd)
{
   struct stat st;
   enum kind k = NONE;
   if (fd < 0 || !nr_nodes || syscall(SYS_fstat, fd, &st))
      return NONE;
   pthread_mutex_lock(&lock);
   for (unsigned i = 0; i < nr_nodes; i++) {
      if (nodes[i].ino == st.st_ino && nodes[i].dev == st.st_dev)
         k = nodes[i].kind;
   }
   pthread_mutex_unlock(&lock);
   return k;
}

static int
fake_node(enum kind kind)
{
   const int fd = syscall(SYS_memfd_create, "fakekbase", MFD_CLOEXEC);
   struct stat st;
   /* Sparse: the executable zone's addresses are its offsets. */
   if (fd < 0 || syscall(SYS_ftruncate, fd, 1ull << 42) || syscall(SYS_fstat, fd, &st))
      abort();
   pthread_mutex_lock(&lock);
   if (nr_nodes == 256)
      abort();
   nodes[nr_nodes].ino = st.st_ino;
   nodes[nr_nodes].dev = st.st_dev;
   nodes[nr_nodes++].kind = kind;
   pthread_mutex_unlock(&lock);
   return fd;
}

static int
do_open(int dir, const char *path, int flags, mode_t mode)
{
   if (path && !strcmp(path, "/dev/mali0"))
      return fake_node(MALI);
   if (path && !strncmp(path, "/dev/dma_heap/", 14))
      return fake_node(HEAP);
   return syscall(SYS_openat, dir, path, flags, mode);
}

#define MODE(last) ({ va_list a; va_start(a, last); mode_t m = va_arg(a, mode_t); va_end(a); m; })
int open(const char *p, int f, ...) { return do_open(AT_FDCWD, p, f, MODE(f)); }
int open64(const char *p, int f, ...) { return do_open(AT_FDCWD, p, f, MODE(f)); }
int openat(int d, const char *p, int f, ...) { return do_open(d, p, f, MODE(f)); }
int openat64(int d, const char *p, int f, ...) { return do_open(d, p, f, MODE(f)); }
int __open_2(const char *p, int f) { return do_open(AT_FDCWD, p, f, 0); }
int __open64_2(const char *p, int f) { return do_open(AT_FDCWD, p, f, 0); }

static int
do_stat(const char *path, struct stat *st)
{
   if (path && !strcmp(path, "/dev/mali0")) {
      memset(st, 0, sizeof(*st));
      st->st_mode = S_IFCHR | 0666;
      st->st_rdev = MALI_RDEV;
      return 0;
   }
   return syscall(SYS_newfstatat, AT_FDCWD, path, st, 0);
}

static int
do_fstat(int fd, struct stat *st)
{
   const int ret = syscall(SYS_fstat, fd, st);
   if (!ret && kind_of(fd) == MALI) {
      st->st_mode = S_IFCHR | 0666;
      st->st_rdev = MALI_RDEV;
   }
   return ret;
}
int stat(const char *p, struct stat *st) { return do_stat(p, st); }
int stat64(const char *p, struct stat64 *st) { return do_stat(p, (struct stat *)st); }
int fstat(int fd, struct stat *st) { return do_fstat(fd, st); }
int fstat64(int fd, struct stat64 *st) { return do_fstat(fd, (struct stat *)st); }

ssize_t
readlink(const char *path, char *buf, size_t size)
{
   int fd;
   if (getenv("FAKEKBASE_LINK") && sscanf(path, "/proc/self/fd/%d", &fd) == 1 && kind_of(fd) == MALI && size > 10)
      return stpcpy(buf, "/dev/mali0") - buf;
   return syscall(SYS_readlinkat, AT_FDCWD, path, buf, size);
}

/* Where the program died, for llvm-symbolizer: qemu-user leaves nothing to look at. */
static void
died(int sig)
{
   void *at[48];
   signal(sig, SIG_DFL);
   backtrace_symbols_fd(at, backtrace(at, 48), 2);
   raise(sig);
}

__attribute__((constructor)) static void
catch(void)
{
   signal(SIGABRT, died);
   signal(SIGSEGV, died);
}

/* Android's kernels have 39 bits of address space, which the driver counts on; here there are more. */
static void *
low(size_t len)
{
   static uint64_t next = 1ull << 37;
   return (void *)(uintptr_t)__atomic_fetch_add(&next, (len + (2 << 20)) & ~4095ull, __ATOMIC_RELAXED);
}

static void *
reserve(size_t len)
{
   const uint64_t big = 2ull << 20;
   const uint64_t p = syscall(SYS_mmap, low(len + big), len + big, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
   const uint64_t start = (p + big - 1) & ~(big - 1);
   if (start > p)
      syscall(SYS_munmap, p, start - p);
   if (start + len < p + len + big)
      syscall(SYS_munmap, start + ((len + 4095) & ~4095ull), p + big - start);
   return (void *)(uintptr_t)start;
}

static void *
do_mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off)
{
   if ((flags & MAP_ANONYMOUS) || kind_of(fd) != MALI)
      return (void *)syscall(SYS_mmap, addr, len, prot, flags, fd, off);

   int buf = -1;
   uint64_t at = off;
   bool first = true;
   pthread_mutex_lock(&lock);
   for (unsigned i = 0; i < 1024 && buf < 0; i++) {
      if (imports[i].cookie && imports[i].cookie == (uint64_t)off) {
         buf = imports[i].fd;
         at = 0;
         imports[i].cookie = 0;
      }
   }
   for (unsigned i = 0; i < nr_anchors && buf < 0 && first; i++) {
      if ((uint64_t)off >= anchors[i].va && (uint64_t)off < anchors[i].va + anchors[i].len) {
         buf = anchors[i].fd;
         at = anchors[i].off + (off - anchors[i].va);
         first = false;
      }
   }
   void *p;
   const uint64_t big = 2ull << 20;
   if (alias.cookie && alias.cookie == (uint64_t)off) {
      p = reserve(len);
      for (uint64_t n = 0; n < alias.count; n++) {
         for (unsigned i = 0; i < nr_anchors; i++) {
            if (anchors[i].va == alias.va)
               syscall(SYS_mmap, (char *)p + n * alias.size, alias.size, prot, flags | MAP_FIXED,
                       anchors[i].fd >= 0 ? anchors[i].fd : fd, anchors[i].off);
         }
      }
      alias.cookie = 0;
      first = false;
   } else {
      /* kbase aligns what is 2 MB or more to 2 MB. */
      if (first && len >= big && !addr) {
         addr = reserve(len);
         flags |= MAP_FIXED;
      } else if (!addr) {
         addr = low(len);
      }
      p = (void *)syscall(SYS_mmap, addr, len, prot, flags, buf >= 0 ? buf : fd, at);
   }
   if (first && p != MAP_FAILED) {
      if ((uintptr_t)p >> 39)
         abort();
      if (nr_anchors == 1 << 16)
         abort();
      anchors[nr_anchors].va = (uintptr_t)p;
      anchors[nr_anchors].len = len;
      anchors[nr_anchors].off = at;
      anchors[nr_anchors++].fd = buf;
   }
   pthread_mutex_unlock(&lock);
   return p;
}

int
munmap(void *addr, size_t len)
{
   pthread_mutex_lock(&lock);
   for (unsigned i = 0; i < nr_anchors; i++) {
      if (anchors[i].va == (uintptr_t)addr) {
         if (anchors[i].fd >= 0)
            close(anchors[i].fd);
         anchors[i] = anchors[--nr_anchors];
         break;
      }
   }
   pthread_mutex_unlock(&lock);
   return syscall(SYS_munmap, addr, len);
}

static void
queue_io(uint64_t handle, void *io)
{
   for (unsigned i = 0; i < nr_rings; i++) {
      if ((uint64_t)(uintptr_t)rings[i].out == handle) {
         rings[i].in = (uint64_t *)((char *)io + 4096);
         rings[i].out = (uint64_t *)((char *)io + 8192);
      }
   }
}

/* The three pages of a queue's doorbell, input and output are recognised by their handle. */
#define QUEUE_IO (1ull << 41)
void *
mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off)
{
   void *p = do_mmap(addr, len, prot, flags, fd, off);
   if (p != MAP_FAILED && (uint64_t)off >= QUEUE_IO && kind_of(fd) == MALI) {
      pthread_mutex_lock(&lock);
      queue_io(off, p);
      pthread_mutex_unlock(&lock);
   }
   return p;
}
void *mmap64(void *a, size_t l, int p, int f, int fd, off_t o) { return mmap(a, l, p, f, fd, o); }

int
poll(struct pollfd *p, nfds_t n, int timeout)
{
   struct pollfd q[64];
   struct timespec ts = {timeout / 1000, timeout % 1000 * 1000000l};
   if (n > 64)
      return syscall(SYS_ppoll, p, n, timeout < 0 ? NULL : &ts, NULL, 0);
   /* The kernel never has an event of its own for the driver. */
   for (nfds_t i = 0; i < n; i++) {
      q[i] = p[i];
      if (kind_of(p[i].fd) == MALI)
         q[i].fd = -1;
   }
   const int ret = syscall(SYS_ppoll, q, n, timeout < 0 ? NULL : &ts, NULL, 0);
   for (nfds_t i = 0; i < n; i++)
      p[i].revents = q[i].revents;
   return ret;
}

static unsigned
prop(uint8_t *buf, unsigned at, unsigned id, uint64_t value)
{
   const uint32_t header = id << 2 | 3;
   if (buf) {
      memcpy(buf + at, &header, 4);
      memcpy(buf + at + 4, &value, 8);
   }
   return at + 12;
}

/* The tablet's GPU ID and texture formats are recorded in tools/docs; the rest are the values the driver takes when the
 * kernel names none, or a G720's. */
static int
gpuprops(uint8_t *buf)
{
   unsigned n = 0;
   n = prop(buf, n, 55, 0x0f080600f0000103ull); /* GPU_ID */
   /* Both MC16, but the sparse ID range changes the size of TLS and WLS. */
   n = prop(buf, n, 25, getenv("FAKEKBASE_XRING_MASK") ? 0x4770777 : 0xffff);
   n = prop(buf, n, 9, 0xc3ffff9e);             /* TEXTURE_FEATURES_0 */
   n = prop(buf, n, 32, 0x2830);                /* MMU_FEATURES */
   n = prop(buf, n, 51, 0x809);                 /* TILER_FEATURES */
   n = prop(buf, n, 30, 0x50000004);            /* CORE_FEATURES */
   n = prop(buf, n, 59, 0x10010000);            /* THREAD_FEATURES */
   n = prop(buf, n, 29, 0x07150206);            /* L2_FEATURES */
   n = prop(buf, n, 18, 2048);                  /* MAX_THREADS */
   n = prop(buf, n, 19, 1024);                  /* MAX_WORKGROUP_SIZE */
   return n;
}

static void
run_ring(uint64_t va)
{
   for (unsigned i = 0; i < nr_rings; i++) {
      if (rings[i].va != va || !rings[i].in)
         continue;
      const uint64_t *cs = (const uint64_t *)(uintptr_t)va;
      const uint64_t end = rings[i].in[0];
      uint64_t reg[256] = {0};
      for (; rings[i].done < end; rings[i].done += 8) {
         const uint64_t ins = cs[rings[i].done % rings[i].size / 8];
         switch (ins >> 56) {
         case 1: /* MOVE48 */
         case 2: /* MOVE32 */
            reg[ins >> 48 & 0xff] = ins & 0xffffffffffffull;
            break;
         case 51: /* SYNC_ADD64 */
            __atomic_fetch_add((uint64_t *)(uintptr_t)reg[ins >> 40 & 0xff], reg[ins >> 32 & 0xff], __ATOMIC_SEQ_CST);
            break;
         }
      }
      rings[i].out[0] = end;
   }
}

static int
mali_ioctl(unsigned long op, void *arg)
{
   uint64_t *a = arg;
   int ret = 0;

   if (TYPE(op) != 0x80) {
      LOG("ioctl type %#lx nr %lu on mali0", TYPE(op), NR(op));
      errno = ENOTTY;
      return -1;
   }
   pthread_mutex_lock(&lock);
   switch (NR(op)) {
   case 52: /* the CSF handshake */
      ((uint16_t *)arg)[1] = 39;
      break;
   case 0:
      errno = EPERM;
      ret = -1;
      break;
   case 3: /* GET_GPUPROPS */
      ret = gpuprops(((uint32_t *)arg)[2] ? (uint8_t *)(uintptr_t)a[0] : NULL);
      break;
   case 5: { /* MEM_ALLOC */
      const uint64_t size = a[0] * 4096, flags = a[3];
      LOG("MEM_ALLOC bytes=%llu flags=%#llx", (unsigned long long)size,
          (unsigned long long)flags);
      uint64_t *next = flags & 0x10 ? &next_exec : &next_cookie;
      a[0] = flags;
      a[1] = *next;
      *next += size;
      break;
   }
   case 22: { /* MEM_IMPORT */
      const uint32_t type = ((uint32_t *)arg)[4];
      const int fd = *(int *)(uintptr_t)a[1];
      const off_t size = type == 2 ? lseek(fd, 0, SEEK_END) : 0;
      if (size <= 0) {
         LOG("import of type %u refused", type);
         errno = EINVAL;
         ret = -1;
         break;
      }
      unsigned i = 0;
      while (i < 1023 && imports[i].cookie)
         i++;
      imports[i].cookie = next_cookie;
      imports[i].fd = fcntl(fd, F_DUPFD_CLOEXEC, 0);
      LOG("import of a %ld byte dma-buf", (long)size);
      a[0] = 0x500f;
      a[1] = next_cookie;
      a[2] = (size + 4095) / 4096;
      next_cookie += (size + 4095) & ~4095ull;
      break;
   }
   case 21: { /* MEM_ALIAS */
      const uint64_t *entry = (const uint64_t *)(uintptr_t)a[3];
      alias.cookie = next_cookie;
      alias.va = entry[0];
      alias.size = a[1] * 4096;
      alias.count = a[2];
      a[2] *= a[1];
      a[0] = 0x500f;
      a[1] = next_cookie;
      next_cookie += a[2] * 4096;
      break;
   }
   case 36: /* CS_QUEUE_REGISTER */
      if (nr_rings == 256)
         abort();
      rings[nr_rings].va = a[0];
      rings[nr_rings].size = (uint32_t)a[1];
      rings[nr_rings].done = 0;
      rings[nr_rings++].in = NULL;
      break;
   case 39: /* CS_QUEUE_BIND */
      for (unsigned i = nr_rings; i-- > 0;) {
         if (rings[i].va == a[0]) {
            const uint64_t handle = QUEUE_IO + i * 16384ull;
            rings[i].out = (uint64_t *)(uintptr_t)handle;
            a[0] = handle;
            break;
         }
      }
      break;
   case 37: /* CS_QUEUE_KICK */
      run_ring(a[0]);
      break;
   case 41: /* CS_QUEUE_TERMINATE */
      for (unsigned i = 0; i < nr_rings; i++) {
         if (rings[i].va == a[0])
            rings[i].va = 0;
      }
      break;
   case 45: /* KCPU_QUEUE_CREATE */
      memset(arg, 0, 8);
      break;
   case 47: { /* KCPU_QUEUE_ENQUEUE: everything is done already, so a fence is a signaled one */
      const uint64_t *cmd = (const uint64_t *)(uintptr_t)a[0];
      if ((uint8_t)cmd[0] == 0)
         *(int *)(uintptr_t)cmd[1] = eventfd(1, EFD_CLOEXEC);
      break;
   }
   case 48: /* CS_TILER_HEAP_INIT */
      a[0] = 0x7000000000ull;
      a[1] = 0x7000100000ull;
      break;
   case 51: { /* CS_GET_GLB_IFACE */
      uint32_t *groups = (uint32_t *)(uintptr_t)a[1], *streams = (uint32_t *)(uintptr_t)a[2], *out = arg;
      groups[1] = 8;
      for (unsigned i = 0; i < 8; i++)
         streams[i * 2] = 0x7107f;
      out[2] = 8;
      out[4] = 64;
      break;
   }
   case 58: /* CS_QUEUE_GROUP_CREATE */
      memset(arg, 0, 8);
      break;
   case 1: case 7: case 14: case 29: case 30: case 38: case 43: case 44: case 46: case 49:
      break;
   default:
      LOG("kbase request %lu", NR(op));
   }
   pthread_mutex_unlock(&lock);
   return ret;
}

int
ioctl(int fd, unsigned long op, ...)
{
   va_list va;
   va_start(va, op);
   void *arg = va_arg(va, void *);
   va_end(va);

   if (TYPE(op) == 'b' && NR(op) <= 3) { /* a dma-buf: SYNC, SET_NAME, EXPORT_SYNC_FILE, IMPORT_SYNC_FILE */
      int *flags_fd = arg;
      if (NR(op) >= 2 && getenv("FAKEKBASE_NO_SYNC_FILE")) {
         errno = ENOTTY;
         return -1;
      }
      if (NR(op) == 2)
         flags_fd[1] = eventfd(1, EFD_CLOEXEC);
      if (NR(op) == 3 && fcntl(flags_fd[1], F_GETFD) < 0) {
         LOG("IMPORT_SYNC_FILE of a bad fd %d", flags_fd[1]);
         errno = EINVAL;
         return -1;
      }
      if (NR(op) >= 2)
         LOG("%s_SYNC_FILE", NR(op) == 2 ? "EXPORT" : "IMPORT");
      return 0;
   }
   if (TYPE(op) == '>' && NR(op) == 3) { /* SYNC_IOC_MERGE */
      int *m = arg;
      m[9] = eventfd(1, EFD_CLOEXEC);
      return 0;
   }
   switch (kind_of(fd)) {
   case MALI:
      return mali_ioctl(op, arg);
   case HEAP: {
      struct { uint64_t len; uint32_t fd, fd_flags; uint64_t flags; } *d = arg;
      const int buf = syscall(SYS_memfd_create, "dmabuf", MFD_CLOEXEC);
      if (buf < 0 || syscall(SYS_ftruncate, buf, d->len))
         return -1;
      d->fd = buf;
      LOG("dma-buf of %lu bytes", (unsigned long)d->len);
      return 0;
   }
   default:
      return real_ioctl(fd, op, arg);
   }
}
