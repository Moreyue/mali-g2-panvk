/* glxalpha: does a transparent OpenGL window keep its alpha on this X display?
 *
 * Steam's web helper draws its interface through one depth-32 GLX window. Without a context for it,
 * or with alpha lost on the way, the overlay covers the game in black. Prints each step, then the
 * alpha the X server holds after glClear(0, 0, 0, 0) and after glClear(.5, 0, 0, .5).
 * libX11 and libGL are opened at run time: no headers or import libraries are needed.
 * The window is override-redirect, 64x64 and never mapped unless "map" is given.
 *
 * "loop <frames> <width> <height>" clears and swaps instead and prints the memory the kernel counts
 * for this process (RssFile holds the GPU pages on kbase). It stops by itself above 1 GB.
 * A fifth argument adds what a web compositor does each frame, as a bit mask: 1 new textures, uploaded,
 * drawn and deleted; 2 a new render target; 4 fences; 8 uploads through a new buffer; 16 read back.
 */
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef unsigned long XID;
typedef struct { void *visual; XID visualid; int screen, depth, klass; unsigned long r, g, b; int cmap, bits; } VisInfo;
typedef struct {
   XID bgpix; unsigned long bg; XID bdpix; unsigned long bd; int bitg, wing, bs; unsigned long bp, bpx;
   int su; long em, dnp; int ovr; XID cmap, cursor;
} SetAttr;
typedef struct { int width, height, xoffset, format; char *data; int bo, bu, bbo, pad, depth, bpl, bpp; } ImgHead;
#define F(ret, name, ...) static ret (*name)(__VA_ARGS__)
F(void *, XOpenDisplay, const char *); F(int, XDefaultScreen, void *); F(XID, XRootWindow, void *, int);
F(XID, XCreateColormap, void *, XID, void *, int); F(int, XSync, void *, int); F(int, XMapWindow, void *, XID);
F(XID, XCreateWindow, void *, XID, int, int, unsigned, unsigned, unsigned, int, unsigned, void *, unsigned long, SetAttr *);
F(void *, XGetImage, void *, XID, int, int, unsigned, unsigned, unsigned long, int);
F(void *, XSetErrorHandler, int (*)(void *, void *));
F(void **, glXChooseFBConfig, void *, int, const int *, int *); F(VisInfo *, glXGetVisualFromFBConfig, void *, void *);
F(int, glXGetFBConfigAttrib, void *, void *, int, int *);
F(void *, glXCreateNewContext, void *, void *, int, void *, int); F(int, glXMakeCurrent, void *, XID, void *);
F(void, glXSwapBuffers, void *, XID); F(void *, glXGetProcAddressARB, const char *); F(int, glXIsDirect, void *, void *);
F(const char *, glGetString, unsigned); F(void, glClearColor, float, float, float, float); F(void, glClear, unsigned);
F(void, glReadPixels, int, int, int, int, unsigned, unsigned, void *); F(void, glFinish, void);

static int onerr(void *d, void *e) { unsigned char *p = e; printf("X error code %d request %d.%d\n", p[32], p[33], p[34]); return 0; }
#define L(h, n) if (!(n = dlsym(h, #n))) { printf("no %s\n", #n); return 2; }

static long rss(void)
{
   char l[128]; long kb = 0; FILE *f = fopen("/proc/self/status", "r");
   while (f && fgets(l, sizeof l, f)) if (sscanf(l, "RssFile: %ld", &kb) == 1) break;
   if (f) fclose(f);
   return kb / 1024;
}

typedef unsigned U;
F(void, glGenTextures, int, U *); F(void, glDeleteTextures, int, U *); F(void, glBindTexture, U, U); F(void, glEnable, U);
F(void, glTexParameteri, U, U, int); F(void, glTexImage2D, U, int, int, int, int, int, U, U, const void *);
F(void, glTexSubImage2D, U, int, int, int, int, int, U, U, const void *); F(void, glBegin, U); F(void, glEnd, void);
F(void, glTexCoord2f, float, float); F(void, glVertex2f, float, float); F(void, glViewport, int, int, int, int);
F(void, glGenFramebuffers, int, U *); F(void, glBindFramebuffer, U, U); F(void, glDeleteFramebuffers, int, U *);
F(void, glFramebufferTexture2D, U, U, U, U, int); F(void *, glFenceSync, U, U); F(void, glDeleteSync, void *);
F(void, glGenBuffers, int, U *); F(void, glBindBuffer, U, U); F(void, glDeleteBuffers, int, U *);
F(void, glBufferData, U, long, const void *, U);
#define P(n) if (!(n = glXGetProcAddressARB(#n))) { printf("no %s\n", #n); return 2; }

static int load_work(void)
{
   P(glGenTextures) P(glDeleteTextures) P(glBindTexture) P(glEnable) P(glTexParameteri) P(glTexImage2D) P(glTexSubImage2D)
   P(glBegin) P(glEnd) P(glTexCoord2f) P(glVertex2f) P(glViewport) P(glGenFramebuffers) P(glBindFramebuffer)
   P(glDeleteFramebuffers) P(glFramebufferTexture2D) P(glFenceSync) P(glDeleteSync) P(glGenBuffers) P(glBindBuffer)
   P(glDeleteBuffers) P(glBufferData)
   return 0;
}

static void quad(float x, float y, float s)
{
   glBegin(7);
   for (int k = 0; k < 4; k++) { float u = k == 1 || k == 2, v = k > 1; glTexCoord2f(u, v); glVertex2f(x + u * s, y + v * s); }
   glEnd();
}

static U texture(int w, int h, const void *data)
{
   U t; glGenTextures(1, &t); glBindTexture(0xde1, t); glTexParameteri(0xde1, 0x2801, 0x2601);
   glTexImage2D(0xde1, 0, 0x8058, w, h, 0, 0x1908, 0x1401, data); return t;
}

static void work(int m, int W, int H)
{
   static unsigned char px[256 * 256 * 4]; static void *fence[4]; static int f;
   U rt = 0, fb = 0; glEnable(0xde1);
   if (m & 2) {
      rt = texture(W, H, NULL); glGenFramebuffers(1, &fb); glBindFramebuffer(0x8d40, fb);
      glFramebufferTexture2D(0x8d40, 0x8ce0, 0xde1, rt, 0); glViewport(0, 0, W, H); glClear(0x4000);
   }
   for (int i = 0; m & 1 && i < 12; i++) {
      U b = 0, t; px[i] = f;
      if (m & 8) { glGenBuffers(1, &b); glBindBuffer(0x88ec, b); glBufferData(0x88ec, sizeof px, px, 0x88e0); }
      t = texture(256, 256, m & 8 ? NULL : px);
      if (m & 8) { glBindBuffer(0x88ec, 0); glDeleteBuffers(1, &b); }
      quad(-1 + (i % 4) * .5f, -1 + i / 4 * .5f, .5f); glDeleteTextures(1, &t);
   }
   if (m & 16) glReadPixels(0, 0, 256, 256, 0x1908, 0x1401, px);
   if (m & 2) {
      glBindFramebuffer(0x8d40, 0); glBindTexture(0xde1, rt); quad(-1, -1, 2);
      glDeleteFramebuffers(1, &fb); glDeleteTextures(1, &rt);
   }
   if (m & 4) { if (fence[f % 4]) glDeleteSync(fence[f % 4]); fence[f % 4] = glFenceSync(0x9117, 0); }
   f++;
}

int main(int argc, char **argv)
{
   int loop = argc > 4 && !strcmp(argv[1], "loop") ? atoi(argv[2]) : 0;
   int W = loop ? atoi(argv[3]) : 64, H = loop ? atoi(argv[4]) : 64;
   int mode = loop && argc > 5 ? atoi(argv[5]) : 0;
   int map = argc > 1 && !strcmp(argv[1], "map");
   setvbuf(stdout, NULL, _IONBF, 0);
   void *x = dlopen("libX11.so.6", RTLD_NOW | RTLD_GLOBAL), *g = dlopen("libGL.so.1", RTLD_NOW | RTLD_GLOBAL);
   if (!x || !g) { printf("dlopen: %s\n", dlerror()); return 2; }
   L(x, XOpenDisplay) L(x, XDefaultScreen) L(x, XRootWindow) L(x, XCreateColormap) L(x, XSync) L(x, XMapWindow)
   L(x, XCreateWindow) L(x, XGetImage) L(x, XSetErrorHandler)
   L(g, glXChooseFBConfig) L(g, glXGetVisualFromFBConfig) L(g, glXGetFBConfigAttrib) L(g, glXCreateNewContext)
   L(g, glXMakeCurrent) L(g, glXSwapBuffers) L(g, glXGetProcAddressARB) L(g, glXIsDirect) L(g, glGetString)
   L(g, glClearColor) L(g, glClear) L(g, glReadPixels) L(g, glFinish)
   void *d = XOpenDisplay(NULL);
   if (!d) { printf("no display\n"); return 2; }
   XSetErrorHandler(onerr);
   int scr = XDefaultScreen(d), n = 0;
   /* render type RGBA, drawable window, double buffer, 8888 */
   int want[] = {0x8011, 1, 0x8010, 1, 5, 1, 8, 8, 9, 8, 10, 8, 11, 8, 0};
   void **cfg = glXChooseFBConfig(d, scr, want, &n);
   printf("fbconfigs with alpha: %d\n", cfg ? n : -1);
   if (argc > 1 && !strcmp(argv[1], "versions")) {
      /* which core contexts can be made: Steam's own compositor needs 4.3 (its shaders say #version 430) */
      typedef void *(*mk_t)(void *, void *, void *, int, const int *);
      mk_t mk = (mk_t)glXGetProcAddressARB("glXCreateContextAttribsARB");
      static const int v[] = {21, 30, 31, 32, 33, 40, 41, 42, 43, 44, 45, 46};
      for (unsigned i = 0; mk && n && i < sizeof v / sizeof *v; i++) {
         int at[] = {0x2091, v[i] / 10, 0x2092, v[i] % 10, 0x9126, v[i] >= 32 ? 1 : 2, 0};
         printf("GL %d.%d %s: %s\n", v[i] / 10, v[i] % 10, v[i] >= 32 ? "core" : "any", mk(d, cfg[0], NULL, 1, at) ? "ok" : "refused");
      }
      void *ctx = glXCreateNewContext(d, cfg[0], 0x8014, NULL, 1);
      VisInfo *vi = glXGetVisualFromFBConfig(d, cfg[0]); XID root = XRootWindow(d, scr);
      SetAttr a = {.ovr = 1, .cmap = XCreateColormap(d, root, vi->visual, 0)};
      XID w = XCreateWindow(d, root, 0, 0, 64, 64, 0, vi->depth, 1, vi->visual, 0x2 | 0x8 | 0x200 | 0x2000, &a);
      if (ctx && glXMakeCurrent(d, w, ctx))
         printf("version %s\nGLSL %s\nextensions %s\n", glGetString(0x1f02), glGetString(0x8b8c), glGetString(0x1f03));
      return 0;
   }
   for (int depth = 32; depth >= 24; depth -= 8) {
      void *c = NULL; VisInfo *vi = NULL;
      for (int i = 0; cfg && i < n && !c; i++)
         if ((vi = glXGetVisualFromFBConfig(d, cfg[i])) && vi->depth == depth) c = cfg[i];
      printf("== depth %d: %s", depth, c ? "" : "no config\n");
      if (!c) continue;
      printf("visual %#lx\n", vi->visualid);
      void *ctx = glXCreateNewContext(d, c, 0x8014, NULL, 1);
      printf("context %s direct %d\n", ctx ? "ok" : "FAILED", ctx ? glXIsDirect(d, ctx) : -1);
      if (!ctx) continue;
      XID root = XRootWindow(d, scr);
      SetAttr a = {.ovr = 1, .cmap = XCreateColormap(d, root, vi->visual, 0)};
      XID w = XCreateWindow(d, root, 0, 0, W, H, 0, vi->depth, 1, vi->visual, 0x2 | 0x8 | 0x200 | 0x2000, &a);
      if (map) XMapWindow(d, w);
      XSync(d, 0);
      int cur = glXMakeCurrent(d, w, ctx);
      printf("make current %s\n", cur ? "ok" : "FAILED");
      if (!cur) continue;
      printf("renderer %s\n", glGetString(0x1f01));
      if (mode && load_work()) return 2;
      for (int i = 0; i < loop; i++) {
         glClearColor(i % 7 / 7.f, 0, 0, .5f); glClear(0x4000); if (mode) work(mode, W, H);
         glXSwapBuffers(d, w);
         if (i % (loop / 8 ? loop / 8 : 1) == 0) printf("frame %d: RssFile %ld MB\n", i, rss());
         if (i % 16 == 0 && rss() > 1024) { printf("frame %d: over 1 GB, stopping\n", i); return 3; }
      }
      if (loop) { glFinish(); usleep(500000); printf("after: RssFile %ld MB\n", rss()); return 0; }
      for (int k = 0; k < 2; k++) {
         unsigned char px[4] = {9, 9, 9, 9};
         glClearColor(k ? .5f : 0, 0, 0, k ? .5f : 0);
         glClear(0x4000); glReadPixels(8, 8, 1, 1, 0x1908, 0x1401, px);
         printf("clear %d: GL reads rgba %d,%d,%d,%d", k, px[0], px[1], px[2], px[3]);
         glXSwapBuffers(d, w); glFinish(); XSync(d, 0); usleep(200000);
         if (map) { ImgHead *im = XGetImage(d, w, 8, 8, 1, 1, ~0ul, 2); if (im) printf(", X holds %#x", *(unsigned *)im->data); }
         printf("\n");
      }
      glXMakeCurrent(d, 0, NULL);
   }
   return 0;
}
