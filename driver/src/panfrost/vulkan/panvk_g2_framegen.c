/*
 * Copyright 2026 mali-g2-project
 * SPDX-License-Identifier: MIT
 */

#include "panvk_g2_framegen.h"
#include "panvk_g2_hud.h"
#include "panvk_g2_interp.h"
#include "panvk_g2_pace.h"
#include "panvk_g2_trace.h"
#ifdef PANVK_G2_LSFG
#include "panvk_g2_lsfg.h"
#endif
#include "panvk_physical_device.h"

#include <dlfcn.h>
#include <link.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include "util/log.h"
#include "util/macros.h"
#include "util/os_time.h"
#include "util/u_atomic.h"
#include "util/u_debug.h"

#include "vk_device.h"
#include "vk_format.h"
#include "vk_physical_device.h"
#include "vk_queue.h"
#include "vk_util.h"
#include "vulkan/vulkan.h"
#include "vulkan/vulkan_android.h"

#include <system/window.h>

DEBUG_GET_ONCE_NUM_OPTION(g2_framegen, "PANVK_G2_FRAMEGEN", -1)
DEBUG_GET_ONCE_NUM_OPTION(g2_hud, "PANVK_G2_HUD", 0)
DEBUG_GET_ONCE_NUM_OPTION(g2_hud_pos, "PANVK_G2_HUD_POS", 0)
DEBUG_GET_ONCE_NUM_OPTION(g2_hud_size, "PANVK_G2_HUD_SIZE", 2)
DEBUG_GET_ONCE_NUM_OPTION(g2_fps_limit, "PANVK_G2_FPS_LIMIT", 0)
DEBUG_GET_ONCE_NUM_OPTION(g2_refresh, "PANVK_G2_REFRESH", 120)
DEBUG_GET_ONCE_NUM_OPTION(g2_pace, "PANVK_G2_PACE", 0)
DEBUG_GET_ONCE_BOOL_OPTION(g2_hold_refresh, "PANVK_G2_HOLD_REFRESH", true)

uint64_t panvk_g2_foreign_waits, panvk_g2_foreign_wait_ns;

enum {
   FG_OFF = 0,
   FG_COUNT = 1,
   FG_REPEAT = 2,
   FG_INTERPOLATE = 3,
   FG_VECTORS = 4,
   FG_LSFG = 5,
};

static int
fg_mode(void)
{
   static int mode = -1;
   int m = p_atomic_read(&mode);
   if (m < 0) {
      m = debug_get_option_g2_framegen();
      if (m < 0)
         m = panvk_process_is("com.totkrecompandroid") ? FG_INTERPOLATE : FG_OFF;
      p_atomic_set(&mode, m);
   }
   return m;
}

/* The overlay (panvk_g2_hud.h): 0 none, 1 frame rate, 2 more. */
static int
fg_hud_level(void)
{
   return CLAMP(debug_get_option_g2_hud(), 0, 2);
}

/* PANVK_G2_FPS_LIMIT: the most frames a second the application may present, 0 for no limit. It only ever slows it. */
static int
fg_fps_limit(void)
{
   const int64_t limit = debug_get_option_g2_fps_limit();
   return limit >= 10 && limit <= 240 ? limit : 0;
}

/* PANVK_G2_PACE: the application's frames are shown evenly (panvk_g2_pace.h). 0 off, 1 at the rate it turns out to have when
 * they are not even by themselves, 2 the same but only for the log, 20..144 at this rate. */
enum {
   FG_PACE_OFF = 0,
   FG_PACE_AUTO = 1,
   FG_PACE_WATCH = 2,
   FG_PACE_SLOWEST = 20,
   FG_PACE_FASTEST = 144,
};

static int
fg_pace_mode(void)
{
   const int64_t mode = debug_get_option_g2_pace();
   return mode == FG_PACE_AUTO || mode == FG_PACE_WATCH || (mode >= FG_PACE_SLOWEST && mode <= FG_PACE_FASTEST) ? mode
                                                                                                                 : FG_PACE_OFF;
}

/* PANVK_G2_REFRESH: the refresh rate asked for while generating, 60..144. */
static int
fg_refresh(void)
{
   const int64_t rate = debug_get_option_g2_refresh();
   return rate >= 60 && rate <= 144 ? rate : 120;
}

#define FG_MAX_SWAPCHAINS 4
#define FG_MAX_IMAGES     16
#define FG_SLOTS          G2_INTERP_SLOTS
/* Spare images: the generated frame being drawn, and one waiting for its refresh. */
#define FG_EXTRA_IMAGES 2
/* A slower screen has no refresh left for generated frames, and waiting for one would halve the
 * application's rate. */
#define FG_SLOWEST_REFRESH_NS 12000000ull
/* The system may let an application queue only so many frames a second and make it sleep in the
 * queue call (Xiaomi's per-game limit does). Generated frames count too, so they would cost the
 * application its own. Presenting a pair otherwise takes well under a millisecond: after this many
 * pairs in a row held longer than that, generation takes a break, twice as long each time. */
#define FG_HELD_NS           4000000ll
#define FG_HELD_PAIRS        8
#define FG_SHORTEST_BREAK_NS 5000000000ll
#define FG_LONGEST_BREAK_NS  80000000000ll
/* Pairs in a row that were not held for the next break to be a short one again. */
#define FG_FREE_PAIRS 300
/* With every second refresh taken by a generated frame the application cannot go above half the
 * refresh rate, and FIFO hides whether it would: it makes one frame in two refreshes either way.
 * What shows is that the screen keeps it waiting for images. After a window with that much waiting,
 * generation stops for another window. An application that speeds up is left alone for a while, one
 * that does not has a limit of its own and is not tried again for a few minutes. */
#define FG_WINDOW          60
#define FG_WAITING_PERCENT 20
#define FG_LIMITED_NS      300000000000ll

/* One generated frame's objects, reused once its fence has signalled. */
struct fg_slot {
   VkCommandBuffer cmd;
   VkFence fence;
   VkSemaphore acquired, drawn_generated, drawn_real;
   bool pending;
};

/* The overlay drawn on a frame presented without a generated one. */
struct fg_hud_slot {
   VkCommandBuffer cmd;
   VkFence fence;
   VkSemaphore drawn;
   bool pending;
};

struct fg_swapchain {
   VkSwapchainKHR handle;
   VkDevice device;
   VkSurfaceKHR surface;
   VkExtent2D extent;
   VkFormat format;
   VkImage images[FG_MAX_IMAGES];
   VkImageView views[FG_MAX_IMAGES]; /* with interp only */
   struct g2_interp *interp;
#ifdef PANVK_G2_LSFG
   struct g2_lsfg *lsfg;
#endif
   uint32_t image_count;
   /* generate: frames are generated for it, else it only has the overlay or is only paced. */
   bool generate, ready, failed, retired;
   VkCommandPool pool;
   struct fg_slot slots[FG_SLOTS];
   unsigned next_slot;
   struct g2_hud *hud;
   bool hud_failed;
   struct fg_hud_slot hud_slots[FG_SLOTS];
   unsigned next_hud_slot;
   /* The overlay's current window of frames. */
   int64_t hud_start_ns, hud_last_ns, hud_max_ns;
   uint64_t hud_frames, hud_generated;
   /* The image the next slot draws into, UINT32_MAX for none yet. It is acquired one frame ahead:
    * a submission waits on the CPU for the screen to let go of it. */
   uint32_t spare;
   /* The application's last presented image, UINT32_MAX for none. It stays with the compositor
    * until the generated frame queued after it is on screen, so its contents are still there. */
   uint32_t previous;
   uint64_t refresh_ns;
   int64_t last_watch_ns;
   struct ANativeWindow *window;
   /* Time between the application's presents and of drawing a generated frame, both smoothed. */
   int64_t last_frame_ns;
   uint64_t interval_ns, draw_ns;
   bool paced;
   unsigned held_pairs, free_pairs;
   int64_t break_ns, break_end_ns;
   /* See FG_WINDOW. */
   bool fast, trying;
   unsigned window_frames;
   int64_t window_start_ns, window_waiting_ns, alone_ns, alone_end_ns, limited_end_ns;
   uint64_t frames, generated, skipped;
   int64_t last_report_ns;
   uint64_t last_frames, last_generated, last_skipped;
   uint64_t acquire_ns, submit_ns, present_ns;
   /* PANVK_G2_PACE. only_paced: the swapchain is as the application asked for it. */
   bool only_paced;
   struct g2_pace pace;
   int64_t pace_watch_ns, pace_report_ns;
   unsigned pace_watch_missed;
   /* The shortest time between two refreshes seen, and whether the screen is asked to keep to it. */
   int64_t fastest_ns;
   bool held;
   uint32_t pace_reported_id;
   int64_t pace_in_ns, pace_present_ns;
   struct {
      unsigned count, cuts;
      float gpu_ms, difference, moving;
      float part_ms[G2_INTERP_PARTS];
   } made;
};

static struct {
   pthread_mutex_t lock;
   struct fg_swapchain swapchains[FG_MAX_SWAPCHAINS];
   struct {
      VkSurfaceKHR surface;
      struct ANativeWindow *window;
   } surfaces[FG_MAX_SWAPCHAINS];
} fg = {.lock = PTHREAD_MUTEX_INITIALIZER};

/* The loader's functions ours stand in for. */
static PFN_vkCreateAndroidSurfaceKHR real_CreateAndroidSurface;
static PFN_vkDestroySurfaceKHR real_DestroySurface;
static PFN_vkCreateSwapchainKHR real_CreateSwapchain;
static PFN_vkDestroySwapchainKHR real_DestroySwapchain;
static PFN_vkGetSwapchainImagesKHR real_GetSwapchainImages;
static PFN_vkAcquireNextImageKHR real_AcquireNextImage;
static PFN_vkQueuePresentKHR real_QueuePresent;
static PFN_vkGetRefreshCycleDurationGOOGLE real_GetRefreshCycleDuration;
static PFN_vkGetPastPresentationTimingGOOGLE real_GetPastPresentationTiming;

static struct fg_swapchain *
fg_find(VkSwapchainKHR handle)
{
   struct fg_swapchain *found = NULL;
   pthread_mutex_lock(&fg.lock);
   for (unsigned i = 0; i < FG_MAX_SWAPCHAINS; i++)
      if (handle && fg.swapchains[i].handle == handle)
         found = &fg.swapchains[i];
   pthread_mutex_unlock(&fg.lock);
   return found;
}

/* Not in our system/window.h. Android 17's loader connects with it instead of API_CONNECT: the API
 * and three flags, all of them int. */
#define FG_WINDOW_API_CONNECT_WITH_LISTENER 57

typedef int (*fg_perform_fn)(struct ANativeWindow *, int, va_list);

static int
fg_perform_with(fg_perform_fn perform, struct ANativeWindow *window, int operation, ...)
{
   va_list args;
   va_start(args, operation);
   const int result = perform(window, operation, args);
   va_end(args);
   return result;
}

/* Windows connected as MEDIA where the caller asked for EGL. The disconnect has to match, and it
 * comes after the surface is gone. */
static struct ANativeWindow *fg_as_media[FG_MAX_SWAPCHAINS];

static bool
fg_swap_media(struct ANativeWindow *from, struct ANativeWindow *to)
{
   for (unsigned i = 0; i < FG_MAX_SWAPCHAINS; i++) {
      struct ANativeWindow *expected = from;
      if (__atomic_compare_exchange_n(&fg_as_media[i], &expected, to, false, __ATOMIC_ACQ_REL,
                                      __ATOMIC_ACQUIRE))
         return true;
   }
   return false;
}

/* The loader connects to the window as EGL, and for EGL the window makes every queued buffer wait
 * for the one queued before it to be drawn. With two buffers a frame that holds the application's
 * thread until its own frame is finished. No other kind of producer waits. */
static int
fg_perform(struct ANativeWindow *window, fg_perform_fn perform, void *data, int operation,
           va_list args)
{
   if (operation != NATIVE_WINDOW_API_CONNECT && operation != NATIVE_WINDOW_API_DISCONNECT &&
       operation != FG_WINDOW_API_CONNECT_WITH_LISTENER)
      return perform(window, operation, args);
   int api = va_arg(args, int);
   if (operation == NATIVE_WINDOW_API_DISCONNECT) {
      if (api == NATIVE_WINDOW_API_EGL && fg_swap_media(window, NULL))
         api = NATIVE_WINDOW_API_MEDIA;
      return fg_perform_with(perform, window, operation, api);
   }
   const bool as_media = api == NATIVE_WINDOW_API_EGL && fg_swap_media(NULL, window);
   if (as_media)
      api = NATIVE_WINDOW_API_MEDIA;
   int result;
   if (operation == FG_WINDOW_API_CONNECT_WITH_LISTENER) {
      const int flag0 = va_arg(args, int), flag1 = va_arg(args, int), flag2 = va_arg(args, int);
      result = fg_perform_with(perform, window, operation, api, flag0, flag1, flag2);
   } else {
      result = fg_perform_with(perform, window, operation, api);
   }
   if (as_media && result)
      fg_swap_media(window, NULL);
   return result;
}

static void
fg_intercept_connect(struct ANativeWindow *window)
{
   int (*intercept)(struct ANativeWindow *,
                    int (*)(struct ANativeWindow *, fg_perform_fn, void *, int, va_list),
                    void *) = NULL;
   void *lib = dlopen("libnativewindow.so", RTLD_NOW | RTLD_LOCAL);
   if (lib)
      intercept = dlsym(lib, "ANativeWindow_setPerformInterceptor");
   const int result = intercept ? intercept(window, fg_perform, NULL) : -1;
   if (result)
      mesa_logw("panvk framegen: the window keeps its wait per buffer (%d)", result);
}

static VKAPI_ATTR VkResult VKAPI_CALL
fg_CreateAndroidSurface(VkInstance instance, const VkAndroidSurfaceCreateInfoKHR *info,
                        const VkAllocationCallbacks *alloc, VkSurfaceKHR *surface)
{
   if (fg_mode() >= FG_REPEAT)
      fg_intercept_connect(info->window);
   const VkResult result = real_CreateAndroidSurface(instance, info, alloc, surface);
   if (result == VK_SUCCESS) {
      pthread_mutex_lock(&fg.lock);
      for (unsigned i = 0; i < FG_MAX_SWAPCHAINS; i++) {
         if (!fg.surfaces[i].surface) {
            fg.surfaces[i].surface = *surface;
            fg.surfaces[i].window = info->window;
            break;
         }
      }
      pthread_mutex_unlock(&fg.lock);
   }
   return result;
}

static VKAPI_ATTR void VKAPI_CALL
fg_DestroySurface(VkInstance instance, VkSurfaceKHR surface, const VkAllocationCallbacks *alloc)
{
   pthread_mutex_lock(&fg.lock);
   for (unsigned i = 0; i < FG_MAX_SWAPCHAINS; i++)
      if (surface && fg.surfaces[i].surface == surface)
         memset(&fg.surfaces[i], 0, sizeof(fg.surfaces[i]));
   pthread_mutex_unlock(&fg.lock);
   real_DestroySurface(instance, surface, alloc);
}

/* HyperOS leaves a game at 60 Hz until its window asks for more. */
static int
fg_ask_refresh(VkSurfaceKHR surface, float fps)
{
   static int (*set_rate)(struct ANativeWindow *, float, int8_t, int8_t);
   if (!set_rate) {
      void *lib = dlopen("libnativewindow.so", RTLD_NOW | RTLD_LOCAL);
      if (lib)
         set_rate = dlsym(lib, "ANativeWindow_setFrameRateWithChangeStrategy");
      if (!set_rate)
         return -1;
   }
   int result = -1;
   pthread_mutex_lock(&fg.lock);
   for (unsigned i = 0; i < FG_MAX_SWAPCHAINS; i++)
      if (fg.surfaces[i].surface == surface)
         result = set_rate(fg.surfaces[i].window, fps, 0 /* at least this rate */, 1 /* always */);
   pthread_mutex_unlock(&fg.lock);
   return result;
}

/* The time from which the screen may show what is queued next. */
static void
fg_show_from(struct fg_swapchain *sc, int64_t time)
{
   native_window_set_buffers_timestamp(sc->window, time);
}

/* The loader destroys a retired swapchain's images: neither they nor its window, which the next
 * swapchain may use already, can be touched again. */
static void
fg_retire(struct fg_swapchain *sc)
{
   sc->failed = sc->retired = true;
   sc->spare = sc->previous = UINT32_MAX;
   sc->window = NULL;
   sc->paced = false;
}

static void
fg_measure_interval(struct fg_swapchain *sc, int64_t now)
{
   const int64_t interval = now - sc->last_frame_ns;
   if (!sc->last_frame_ns || interval > 100000000ll)
      sc->interval_ns = 0;
   else
      sc->interval_ns = sc->interval_ns ? (sc->interval_ns * 7 + interval) / 8 : interval;
   sc->last_frame_ns = now;

   /* Left alone, a pair takes two refreshes in a row. That is even motion only when the application
    * makes a frame every second refresh; a slower one needs its own frame held back. */
   const uint64_t half = sc->interval_ns / 2;
   const bool paced = sc->generate && sc->window && half * 4 > sc->refresh_ns * (sc->paced ? 5 : 6);
   if (sc->paced && !paced)
      fg_show_from(sc, NATIVE_WINDOW_TIMESTAMP_AUTO);
   sc->paced = paced;
}

/* Whether the application leaves room for generated frames, from its last window of frames. */
static void
fg_watch_room(struct fg_swapchain *sc, int64_t now)
{
   if (!sc->window_start_ns || !sc->interval_ns || !sc->refresh_ns) {
      sc->window_start_ns = now;
      sc->window_waiting_ns = sc->window_frames = 0;
      return;
   }
   if (++sc->window_frames < FG_WINDOW)
      return;
   const int64_t time = now - sc->window_start_ns;
   const int64_t two = 2 * FG_WINDOW * (int64_t)sc->refresh_ns;
   const bool above = time * 20 < two * 17; /* 70 fps at 120 Hz */
   const bool waiting = sc->window_waiting_ns * 100 > time * FG_WAITING_PERCENT;
   sc->window_start_ns = now;
   sc->window_waiting_ns = sc->window_frames = 0;

   if (above) {
      if (!sc->fast) {
         sc->alone_ns = CLAMP(sc->alone_ns * 2, FG_SHORTEST_BREAK_NS, FG_LONGEST_BREAK_NS);
         sc->alone_end_ns = now + sc->alone_ns;
         mesa_logi("panvk framegen: the application makes %.0f frames/s by itself, not generating",
                   FG_WINDOW * 1e9 / time);
      }
      sc->fast = true;
      sc->trying = false;
   } else if (sc->fast) {
      sc->fast = now < sc->alone_end_ns;
   } else if (sc->trying) {
      sc->trying = false;
      sc->limited_end_ns = now + FG_LIMITED_NS;
      mesa_logi("panvk framegen: no faster alone (%.0f frames/s), generating again",
                FG_WINDOW * 1e9 / time);
   } else if (now >= sc->limited_end_ns && waiting && time * 20 < two * 21) {
      sc->trying = true;
      mesa_logi("panvk framegen: the application waits for images, trying without generation");
   }
}

/* Keeps asking, since the application may ask for its own rate at any time, and looks at what the
 * screen does. */
static void
fg_watch_refresh(struct fg_swapchain *sc)
{
   const int64_t now = os_time_get_nano();
   const bool slow = !sc->refresh_ns || sc->refresh_ns > FG_SLOWEST_REFRESH_NS;
   if (sc->last_watch_ns && now - sc->last_watch_ns < (slow ? 500000000ll : 5000000000ll))
      return;
   const int asked = fg_ask_refresh(sc->surface, fg_refresh());
   VkRefreshCycleDurationGOOGLE cycle = {0};
   if (real_GetRefreshCycleDuration(sc->device, sc->handle, &cycle) != VK_SUCCESS)
      cycle.refreshDuration = 0;
   if (!sc->last_watch_ns || cycle.refreshDuration != sc->refresh_ns)
      mesa_logi("panvk framegen: the screen refreshes every %.2f ms (asked for %d Hz: %d)",
                cycle.refreshDuration / 1e6, fg_refresh(), asked);
   sc->refresh_ns = cycle.refreshDuration;
   sc->last_watch_ns = now;
}

/* An application that asked for frames as soon as possible, torn or not, is left alone. */
static void
fg_add_paced(VkDevice device, VkSurfaceKHR surface, VkSwapchainKHR swapchain, VkPresentModeKHR mode)
{
   struct fg_swapchain sc = {
      .handle = swapchain,
      .device = device,
      .surface = surface,
      .only_paced = true,
      .spare = UINT32_MAX,
      .previous = UINT32_MAX,
   };
   const bool can = mode >= VK_PRESENT_MODE_MAILBOX_KHR && mode <= VK_PRESENT_MODE_FIFO_RELAXED_KHR &&
                    real_GetSwapchainImages(device, swapchain, &sc.image_count, NULL) == VK_SUCCESS &&
                    sc.image_count <= FG_MAX_IMAGES;
   pthread_mutex_lock(&fg.lock);
   for (unsigned i = 0; i < FG_MAX_SWAPCHAINS; i++)
      if (fg.surfaces[i].surface == surface)
         sc.window = fg.surfaces[i].window;
   /* A paced swapchain before this one may have left its last time behind, whether or not this one is paced. */
   if (sc.window)
      fg_show_from(&sc, NATIVE_WINDOW_TIMESTAMP_AUTO);
   for (unsigned i = 0; can && sc.window && i < FG_MAX_SWAPCHAINS; i++) {
      if (!fg.swapchains[i].handle) {
         fg.swapchains[i] = sc;
         break;
      }
   }
   pthread_mutex_unlock(&fg.lock);
}

/* PANVK_G2_HOLD_REFRESH: HyperOS gives a game the fast screen for three seconds after an input, then the slow one, and each
 * change is two or three refreshes without a new frame. A stick that is held still is no input: it happens over and over.
 * Once the screen has slowed down under an application that keeps presenting, it is asked to stay fast. Only where the fast
 * rate is a multiple of the slow one, so that whatever was even stays even. */
static void
fg_hold_refresh(struct fg_swapchain *sc, int64_t now)
{
   const int64_t r = sc->pace.refresh_ns;
   if (!r || !debug_get_option_g2_hold_refresh() || fg_pace_mode() == FG_PACE_WATCH)
      return;
   if (!sc->fastest_ns || r < sc->fastest_ns)
      sc->fastest_ns = r;
   const int64_t n = (r + sc->fastest_ns / 2) / sc->fastest_ns;
   if (!sc->held && !(n >= 2 && g2_pace_near(r, n * sc->fastest_ns, 2) && sc->pace.interval_ns))
      return;
   /* Again now and then: the application may ask for its own rate at any time. */
   if (sc->last_watch_ns && now - sc->last_watch_ns < 5000000000ll)
      return;
   const float rate = roundf(1e9f / sc->fastest_ns);
   const int asked = fg_ask_refresh(sc->surface, rate);
   if (!sc->held)
      mesa_logi("panvk pace: the screen slowed down to %.2f ms, asked it to stay at %.0f Hz (%d)", r / 1e6, rate, asked);
   sc->held = true;
   sc->last_watch_ns = now;
}

/* When this frame is to be on screen. Called at each present of a swapchain without generated frames. */
static void
fg_pace(struct fg_swapchain *sc, VkPresentTimeGOOGLE *time)
{
   const int64_t now = os_time_get_nano();
   struct g2_pace *p = &sc->pace;

   /* The screen changes its rate with every touch and some time after. Frames placed for the old rate come late or replace one
    * another, so look at once when one was late. */
   const int64_t watch_ns = p->missed != sc->pace_watch_missed ? 16000000ll : 250000000ll;
   if (!sc->pace_watch_ns || now - sc->pace_watch_ns > watch_ns) {
      const int64_t before = p->refresh_ns;
      p->rate = fg_pace_mode() >= FG_PACE_SLOWEST ? fg_pace_mode() : 0;
      p->images = sc->image_count;
      VkRefreshCycleDurationGOOGLE cycle = {0};
      if (real_GetRefreshCycleDuration(sc->device, sc->handle, &cycle) != VK_SUCCESS)
         cycle.refreshDuration = 0;
      g2_pace_set_refresh(p, cycle.refreshDuration);
      if (!sc->pace_watch_ns || (panvk_g2_diagnostics && llabs(p->refresh_ns - before) > 1000000))
         mesa_logi("panvk pace: the screen refreshes every %.2f ms", p->refresh_ns / 1e6);
      sc->pace_watch_ns = now;
      sc->pace_watch_missed = p->missed;
      fg_hold_refresh(sc, now);
   }

   VkPastPresentationTimingGOOGLE past[G2_PACE_FRAMES];
   uint32_t count = ARRAY_SIZE(past);
   const VkResult result = real_GetPastPresentationTiming(sc->device, sc->handle, &count, past);
   for (uint32_t i = 0; result >= VK_SUCCESS && i < count; i++)
      g2_pace_shown(p, past[i].presentID, past[i].actualPresentTime);

   const int64_t from = g2_pace_present(p, now);
   const bool set = from && fg_pace_mode() != FG_PACE_WATCH;
   fg_show_from(sc, set ? from : NATIVE_WINDOW_TIMESTAMP_AUTO);
   /* The number to know it by later; the time is set already, and 0 leaves it alone. */
   *time = (VkPresentTimeGOOGLE){.presentID = p->id};

   if (!sc->pace_report_ns)
      sc->pace_report_ns = now;
   if (now - sc->pace_report_ns >= 10000000000ll) {
      const int64_t waited = p_atomic_xchg(&sc->window_waiting_ns, 0);
      const unsigned frames = MAX2(p->id - sc->pace_reported_id, 1);
      mesa_logi("panvk pace: frame %u, %u shown late, %u moved later, %u earlier, lead %.1f ms, screen %.1f ms, %u images, "
                "a frame: %.2f ms waiting for them, %.2f here, %.2f presenting, %.2f in %.2f waits for fences, %.2f frames/s, %u placed, left alone again %u times", p->id, p->missed, p->later, p->earlier,
                p->lead_ns / 1e6, p->refresh_ns / 1e6, sc->image_count, waited / 1e6 / frames,
                sc->pace_in_ns / 1e6 / frames, sc->pace_present_ns / 1e6 / frames,
                p_atomic_xchg(&panvk_g2_foreign_wait_ns, 0) / 1e6 / frames,
                (double)p_atomic_xchg(&panvk_g2_foreign_waits, 0) / frames, frames * 1e9 / (now - sc->pace_report_ns), p->placed, p->left);
      sc->pace_in_ns = sc->pace_present_ns = 0;
      p->placed = p->missed = p->later = p->earlier = p->left = 0;
      sc->pace_report_ns = now;
      sc->pace_reported_id = p->id;
   }
}

static VKAPI_ATTR VkResult VKAPI_CALL
fg_CreateSwapchain(VkDevice device, const VkSwapchainCreateInfoKHR *info,
                   const VkAllocationCallbacks *alloc, VkSwapchainKHR *swapchain)
{
   const int mode = fg_mode();
   const bool usable = mode >= FG_REPEAT && info->imageArrayLayers == 1 && !info->flags &&
                       (info->presentMode == VK_PRESENT_MODE_FIFO_KHR ||
                        info->presentMode == VK_PRESENT_MODE_FIFO_RELAXED_KHR ||
                        info->presentMode == VK_PRESENT_MODE_MAILBOX_KHR ||
                        info->presentMode == VK_PRESENT_MODE_IMMEDIATE_KHR);
   const bool overlay = fg_hud_level() && info->imageArrayLayers == 1 &&
                        panvk_g2_hud_format_ok(info->imageFormat);
   VkResult result;

   struct fg_swapchain *old = fg_find(info->oldSwapchain);
   if (old)
      fg_retire(old);

   mesa_logi("panvk framegen: swapchain %ux%u format %d mode %d images %u usage 0x%x flags 0x%x%s",
             info->imageExtent.width, info->imageExtent.height, info->imageFormat,
             info->presentMode, info->minImageCount, info->imageUsage, info->flags,
             usable ? "" : overlay ? ", only the overlay" : ", left as it is");
   if (!usable && !overlay) {
      result = real_CreateSwapchain(device, info, alloc, swapchain);
      if (result == VK_SUCCESS && fg_pace_mode() != FG_PACE_OFF)
         fg_add_paced(device, info->surface, *swapchain, info->presentMode);
      return result;
   }

   VkSwapchainCreateInfoKHR ours = *info;
   if (usable) {
      ours.minImageCount += FG_EXTRA_IMAGES;
      /* LSFG copies the frames in and out, and falls back to interpolation without its DLL. */
      ours.imageUsage |= mode == FG_LSFG
                            ? VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                 VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT
                         : mode >= FG_INTERPOLATE
                            ? VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT
                            : VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
      /* Both frames of a pair are queued together: only FIFO shows each of them. */
      ours.presentMode = VK_PRESENT_MODE_FIFO_KHR;
   }
   /* The overlay is copied in. */
   if (overlay)
      ours.imageUsage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
   result = real_CreateSwapchain(device, &ours, alloc, swapchain);
   if (result != VK_SUCCESS) {
      mesa_logw("panvk framegen: the swapchain with spare images or the overlay failed (%d)", result);
      /* The old one is retired by the first try, and a retired one is refused. */
      ours = *info;
      ours.oldSwapchain = VK_NULL_HANDLE;
      return real_CreateSwapchain(device, &ours, alloc, swapchain);
   }

   struct fg_swapchain sc = {
      .handle = *swapchain,
      .device = device,
      .surface = info->surface,
      .extent = info->imageExtent,
      .format = info->imageFormat,
      .image_count = FG_MAX_IMAGES,
      .generate = usable,
      .spare = UINT32_MAX,
      .previous = UINT32_MAX,
   };
   result = real_GetSwapchainImages(device, *swapchain, &sc.image_count, sc.images);
   if (result != VK_SUCCESS) {
      mesa_logw("panvk framegen: %u images or more, not generating", sc.image_count);
      return VK_SUCCESS;
   }
   mesa_logi("panvk framegen: %u images, %u of them spare%s", sc.image_count, usable ? FG_EXTRA_IMAGES : 0,
             overlay ? ", with the overlay" : "");

   pthread_mutex_lock(&fg.lock);
   for (unsigned i = 0; i < FG_MAX_SWAPCHAINS; i++)
      if (fg.surfaces[i].surface == sc.surface)
         sc.window = fg.surfaces[i].window;
   /* A paced swapchain before this one may have left its last time behind. */
   if (sc.window)
      fg_show_from(&sc, NATIVE_WINDOW_TIMESTAMP_AUTO);
   for (unsigned i = 0; i < FG_MAX_SWAPCHAINS; i++) {
      if (!fg.swapchains[i].handle) {
         fg.swapchains[i] = sc;
         break;
      }
   }
   pthread_mutex_unlock(&fg.lock);
   return VK_SUCCESS;
}

static const struct vk_device_dispatch_table *
fg_table(VkDevice device)
{
   VK_FROM_HANDLE(vk_device, dev, device);
   return &dev->dispatch_table;
}

static void
fg_free_objects(struct fg_swapchain *sc)
{
   const struct vk_device_dispatch_table *t = fg_table(sc->device);
   for (unsigned i = 0; i < FG_SLOTS; i++) {
      struct fg_slot *slot = &sc->slots[i];
      if (slot->pending)
         t->WaitForFences(sc->device, 1, &slot->fence, VK_TRUE, 1000000000ull);
      t->DestroyFence(sc->device, slot->fence, NULL);
      t->DestroySemaphore(sc->device, slot->acquired, NULL);
      t->DestroySemaphore(sc->device, slot->drawn_generated, NULL);
      t->DestroySemaphore(sc->device, slot->drawn_real, NULL);
   }
   for (unsigned i = 0; i < FG_SLOTS; i++) {
      struct fg_hud_slot *slot = &sc->hud_slots[i];
      if (slot->pending)
         t->WaitForFences(sc->device, 1, &slot->fence, VK_TRUE, 1000000000ull);
      t->DestroyFence(sc->device, slot->fence, NULL);
      t->DestroySemaphore(sc->device, slot->drawn, NULL);
   }
   memset(sc->hud_slots, 0, sizeof(sc->hud_slots));
   panvk_g2_hud_destroy(sc->hud);
   sc->hud = NULL;
   t->DestroyCommandPool(sc->device, sc->pool, NULL);
   panvk_g2_interp_destroy(sc->interp);
   sc->interp = NULL;
#ifdef PANVK_G2_LSFG
   panvk_g2_lsfg_destroy(sc->lsfg);
   sc->lsfg = NULL;
#endif
   for (unsigned i = 0; i < sc->image_count; i++)
      t->DestroyImageView(sc->device, sc->views[i], NULL);
   memset(sc->slots, 0, sizeof(sc->slots));
   sc->pool = VK_NULL_HANDLE;
}

static VKAPI_ATTR void VKAPI_CALL
fg_DestroySwapchain(VkDevice device, VkSwapchainKHR swapchain, const VkAllocationCallbacks *alloc)
{
   struct fg_swapchain *sc = fg_find(swapchain);
   if (sc) {
      fg_free_objects(sc);
      pthread_mutex_lock(&fg.lock);
      memset(sc, 0, sizeof(*sc));
      pthread_mutex_unlock(&fg.lock);
   }
   real_DestroySwapchain(device, swapchain, alloc);
}

static bool
fg_make_interp(struct fg_swapchain *sc)
{
   VK_FROM_HANDLE(vk_device, dev, sc->device);
   const struct vk_device_dispatch_table *t = &dev->dispatch_table;
   for (unsigned i = 0; i < sc->image_count; i++) {
      const VkImageViewCreateInfo view = {
         .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
         .image = sc->images[i],
         .viewType = VK_IMAGE_VIEW_TYPE_2D,
         .format = sc->format,
         .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
      };
      if (t->CreateImageView(sc->device, &view, NULL, &sc->views[i]) != VK_SUCCESS)
         return false;
   }
   VkPhysicalDeviceMemoryProperties2 memory = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2,
   };
   dev->physical->dispatch_table.GetPhysicalDeviceMemoryProperties2(
      vk_physical_device_to_handle(dev->physical), &memory);
   const struct g2_interp_info info = {
      .device = sc->device,
      .table = t,
      .memory = &memory.memoryProperties,
      .tick_ms = dev->physical->properties.timestampPeriod / 1e6,
      .extent = sc->extent,
      .format = sc->format,
      .srgb = vk_format_is_srgb(sc->format),
      .show_vectors = fg_mode() == FG_VECTORS,
   };
   sc->interp = panvk_g2_interp_create(&info);
   return sc->interp != NULL;
}

#ifdef PANVK_G2_LSFG
static bool
fg_make_lsfg(struct fg_swapchain *sc, VkQueue queue, uint32_t queue_family)
{
   VK_FROM_HANDLE(vk_device, dev, sc->device);
   if (!panvk_g2_lsfg_format_ok(sc->format)) {
      mesa_logw("panvk framegen: LSFG takes 8-bit RGBA frames, not format %d", sc->format);
      return false;
   }
   VkPhysicalDeviceMemoryProperties2 memory = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2,
   };
   dev->physical->dispatch_table.GetPhysicalDeviceMemoryProperties2(
      vk_physical_device_to_handle(dev->physical), &memory);
   const struct g2_lsfg_info info = {
      .device = sc->device,
      .queue = queue,
      .queue_family = queue_family,
      .table = &dev->dispatch_table,
      .memory = &memory.memoryProperties,
      .uniform_align = dev->physical->properties.minUniformBufferOffsetAlignment,
      .tick_ms = dev->physical->properties.timestampPeriod / 1e6,
      .extent = sc->extent,
      .format = sc->format,
      .images = sc->images,
      .image_count = sc->image_count,
   };
   sc->lsfg = panvk_g2_lsfg_create(&info);
   return sc->lsfg != NULL;
}
#endif

/* The overlay and the objects to draw it on a frame of its own. Without an overlay (a format it cannot write) frames
 * go on as they are. */
static bool
fg_make_hud(struct fg_swapchain *sc)
{
   VK_FROM_HANDLE(vk_device, dev, sc->device);
   const struct vk_device_dispatch_table *t = &dev->dispatch_table;
   for (unsigned i = 0; i < FG_SLOTS; i++) {
      struct fg_hud_slot *slot = &sc->hud_slots[i];
      const VkCommandBufferAllocateInfo cmd_info = {
         .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
         .commandPool = sc->pool,
         .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
         .commandBufferCount = 1,
      };
      const VkFenceCreateInfo fence_info = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
      const VkSemaphoreCreateInfo sem_info = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
      if (t->AllocateCommandBuffers(sc->device, &cmd_info, &slot->cmd) != VK_SUCCESS ||
          t->CreateFence(sc->device, &fence_info, NULL, &slot->fence) != VK_SUCCESS ||
          t->CreateSemaphore(sc->device, &sem_info, NULL, &slot->drawn) != VK_SUCCESS)
         return false;
   }
   VkPhysicalDeviceMemoryProperties2 memory = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2,
   };
   dev->physical->dispatch_table.GetPhysicalDeviceMemoryProperties2(
      vk_physical_device_to_handle(dev->physical), &memory);
   const struct g2_hud_info info = {
      .device = sc->device,
      .table = t,
      .memory = &memory.memoryProperties,
      .extent = sc->extent,
      .format = sc->format,
      .position = debug_get_option_g2_hud_pos(),
      .size = debug_get_option_g2_hud_size(),
      .lines = fg_hud_level() >= 2 ? 4 : 1,
   };
   sc->hud = panvk_g2_hud_create(&info);
   if (!sc->hud) {
      mesa_logw("panvk hud: none for %ux%u format %d", sc->extent.width, sc->extent.height, sc->format);
      sc->hud_failed = true;
   }
   return true;
}

static bool
fg_make_objects(struct fg_swapchain *sc, VkQueue queue, uint32_t queue_family)
{
   const struct vk_device_dispatch_table *t = fg_table(sc->device);
   const VkCommandPoolCreateInfo pool_info = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
      .queueFamilyIndex = queue_family,
   };
   if (t->CreateCommandPool(sc->device, &pool_info, NULL, &sc->pool) != VK_SUCCESS)
      return false;
   for (unsigned i = 0; i < FG_SLOTS; i++) {
      struct fg_slot *slot = &sc->slots[i];
      const VkCommandBufferAllocateInfo cmd_info = {
         .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
         .commandPool = sc->pool,
         .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
         .commandBufferCount = 1,
      };
      const VkFenceCreateInfo fence_info = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
      /* Exported as a sync file when the image goes back to the window. */
      const VkSemaphoreCreateInfo sem_info = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
      if (t->AllocateCommandBuffers(sc->device, &cmd_info, &slot->cmd) != VK_SUCCESS ||
          t->CreateFence(sc->device, &fence_info, NULL, &slot->fence) != VK_SUCCESS ||
          t->CreateSemaphore(sc->device, &sem_info, NULL, &slot->acquired) != VK_SUCCESS ||
          t->CreateSemaphore(sc->device, &sem_info, NULL, &slot->drawn_generated) != VK_SUCCESS ||
          t->CreateSemaphore(sc->device, &sem_info, NULL, &slot->drawn_real) != VK_SUCCESS)
         return false;
   }
   if (fg_hud_level() && !fg_make_hud(sc))
      return false;
   if (!sc->generate || fg_mode() < FG_INTERPOLATE)
      return true;
#ifdef PANVK_G2_LSFG
   if (fg_mode() == FG_LSFG) {
      if (fg_make_lsfg(sc, queue, queue_family))
         return true;
      mesa_logw("panvk framegen: no LSFG, interpolating instead");
   }
#else
   if (fg_mode() == FG_LSFG)
      mesa_logw("panvk framegen: a driver without LSFG (-Dpanvk-g2-lsfg), interpolating instead");
#endif
   return fg_make_interp(sc);
}

static void
fg_image_barrier(const struct vk_device_dispatch_table *t, VkCommandBuffer cmd, VkImage image,
                 VkImageLayout from, VkImageLayout to)
{
   const VkImageMemoryBarrier2 barrier = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
      .srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
      .srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT,
      .dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
      .dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT,
      .oldLayout = from,
      .newLayout = to,
      .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .image = image,
      .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
   };
   const VkDependencyInfo dep = {
      .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
      .imageMemoryBarrierCount = 1,
      .pImageMemoryBarriers = &barrier,
   };
   t->CmdPipelineBarrier2(cmd, &dep);
}

static void
fg_record_repeat(struct fg_swapchain *sc, VkCommandBuffer cmd, VkImage from, VkImage to)
{
   const struct vk_device_dispatch_table *t = fg_table(sc->device);
   const VkImageCopy region = {
      .srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
      .dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
      .extent = {sc->extent.width, sc->extent.height, 1},
   };
   fg_image_barrier(t, cmd, from, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                    VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
   fg_image_barrier(t, cmd, to, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
   t->CmdCopyImage(cmd, from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to,
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
   fg_image_barrier(t, cmd, from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                    VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
   fg_image_barrier(t, cmd, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
}

static void fg_record_interp(struct fg_swapchain *sc, VkCommandBuffer cmd, unsigned slot_index,
                             uint32_t current, uint32_t spare);
static const char *fg_mode_name(const struct fg_swapchain *sc);

/* Draws the frame between the previous image and the current one into the spare image. */
static VkResult
fg_record(struct fg_swapchain *sc, unsigned slot_index, uint32_t current, uint32_t spare)
{
   const struct vk_device_dispatch_table *t = fg_table(sc->device);
   const VkCommandBuffer cmd = sc->slots[slot_index].cmd;
   const VkCommandBufferBeginInfo begin = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
   };
   const VkImage frames[2] = {sc->images[sc->previous], sc->images[current]};

   VkResult result = t->ResetCommandBuffer(cmd, 0);
   if (result == VK_SUCCESS)
      result = t->BeginCommandBuffer(cmd, &begin);
   if (result != VK_SUCCESS)
      return result;
#ifdef PANVK_G2_LSFG
   if (sc->lsfg) {
      /* sc->frames counts every frame the application presents, so the previous one is right before. */
      panvk_g2_lsfg_record(sc->lsfg, cmd, slot_index, sc->previous, sc->frames - 1, current,
                           sc->frames, sc->images[spare]);
   } else
#endif
   if (!sc->interp)
      fg_record_repeat(sc, cmd, frames[0], sc->images[spare]);
   else
      fg_record_interp(sc, cmd, slot_index, current, spare);
   /* After the generated frame has read the application's: both get the overlay. */
   if (sc->hud) {
      panvk_g2_hud_record(sc->hud, cmd, sc->images[spare]);
      panvk_g2_hud_record(sc->hud, cmd, sc->images[current]);
   }
   return t->EndCommandBuffer(cmd);
}

static void
fg_record_interp(struct fg_swapchain *sc, VkCommandBuffer cmd, unsigned slot_index, uint32_t current,
                 uint32_t spare)
{
   const struct vk_device_dispatch_table *t = fg_table(sc->device);
   const VkImage frames[2] = {sc->images[sc->previous], sc->images[current]};
   for (unsigned i = 0; i < 2; i++)
      fg_image_barrier(t, cmd, frames[i], VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
   fg_image_barrier(t, cmd, sc->images[spare], VK_IMAGE_LAYOUT_UNDEFINED,
                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
   /* sc->frames counts every frame the application presents, so the previous one is right before. */
   panvk_g2_interp_record(sc->interp, cmd, slot_index, sc->views[sc->previous], sc->frames - 1,
                          sc->views[current], sc->frames, sc->views[spare]);
   for (unsigned i = 0; i < 2; i++)
      fg_image_barrier(t, cmd, frames[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                       VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
   fg_image_barrier(t, cmd, sc->images[spare], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
}

/* Takes how long presenting a pair took. */
static void
fg_watch_held(struct fg_swapchain *sc, int64_t now, int64_t presenting_ns)
{
   if (presenting_ns <= FG_HELD_NS) {
      sc->held_pairs = 0;
      if (++sc->free_pairs >= FG_FREE_PAIRS)
         sc->break_ns = 0;
      return;
   }
   sc->free_pairs = 0;
   if (++sc->held_pairs < FG_HELD_PAIRS)
      return;
   sc->held_pairs = 0;
   sc->break_ns = CLAMP(sc->break_ns * 2, FG_SHORTEST_BREAK_NS, FG_LONGEST_BREAK_NS);
   sc->break_end_ns = now + sc->break_ns;
   mesa_logw("panvk framegen: the system holds queued frames back (%.1f ms for the last pair), a "
             "frame rate limit for this application? Not generating for %d s",
             presenting_ns / 1e6, (int)(sc->break_ns / 1000000000ll));
}

static void
fg_report(struct fg_swapchain *sc)
{
   const int64_t now = os_time_get_nano();
   if (!sc->last_report_ns)
      sc->last_report_ns = now;
   if (now - sc->last_report_ns < 5000000000ll)
      return;
   const double secs = (now - sc->last_report_ns) / 1e9;
   const uint64_t frames = sc->frames - sc->last_frames;
   char status[256];
   int n = snprintf(status, sizeof(status), "fps %.1f\nshown %.1f\n", frames / secs,
                    (frames + sc->generated - sc->last_generated) / secs);
   if (sc->made.count)
      n += snprintf(status + n, sizeof(status) - n, "generate %s %.2f ms\n", fg_mode_name(sc),
                    sc->made.gpu_ms / sc->made.count);
   if (sc->refresh_ns)
      n += snprintf(status + n, sizeof(status) - n, "refresh %.0f Hz\n", 1e9 / sc->refresh_ns);
   if (sc->hud)
      n += snprintf(status + n, sizeof(status) - n, "overlay on\n");
   panvk_app_status(status);
   mesa_logi("panvk framegen: %.1f frames/s, %.1f generated/s, %.1f skipped/s, per frame acquire "
             "%.2f ms submit %.2f ms all %.2f ms%s", frames / secs,
             (sc->generated - sc->last_generated) / secs, (sc->skipped - sc->last_skipped) / secs,
             sc->acquire_ns / 1e6 / MAX2(frames, 1), sc->submit_ns / 1e6 / MAX2(frames, 1),
             sc->present_ns / 1e6 / MAX2(frames, 1), sc->paced ? ", spaced evenly" : "");
   if (sc->made.count) {
      const float n = sc->made.count;
      mesa_logi("panvk framegen: GPU %.2f ms per generated frame (%.2f %.2f %.2f %.2f), difference "
                "left %.4f, moving %.0f%%, %u cuts in %u", sc->made.gpu_ms / n,
                sc->made.part_ms[0] / n, sc->made.part_ms[1] / n, sc->made.part_ms[2] / n,
                sc->made.part_ms[3] / n, sc->made.difference / n, 100 * sc->made.moving / n,
                sc->made.cuts, sc->made.count);
   }
   memset(&sc->made, 0, sizeof(sc->made));
   sc->last_report_ns = now;
   sc->last_frames = sc->frames;
   sc->last_generated = sc->generated;
   sc->last_skipped = sc->skipped;
   sc->acquire_ns = sc->submit_ns = sc->present_ns = 0;
}

/* Takes an image for the next slot to draw into, if there is none yet. */
static bool
fg_acquire(struct fg_swapchain *sc, uint64_t timeout_ns)
{
   const struct vk_device_dispatch_table *t = fg_table(sc->device);
   const unsigned slot_index = sc->next_slot;
   struct fg_slot *slot = &sc->slots[slot_index];
   struct g2_interp_stats stats;

   if (sc->spare != UINT32_MAX)
      return true;
   if (slot->pending) {
      if (t->WaitForFences(sc->device, 1, &slot->fence, VK_TRUE, timeout_ns) != VK_SUCCESS)
         return false;
      t->ResetFences(sc->device, 1, &slot->fence);
      slot->pending = false;
      bool measured = sc->interp && panvk_g2_interp_stats(sc->interp, slot_index, &stats);
#ifdef PANVK_G2_LSFG
      measured = measured || (sc->lsfg && panvk_g2_lsfg_stats(sc->lsfg, slot_index, &stats));
#endif
      if (measured) {
         sc->made.count++;
         sc->made.cuts += stats.cut;
         sc->made.gpu_ms += stats.gpu_ms;
         sc->draw_ns = (sc->draw_ns * 7 + (uint64_t)(stats.gpu_ms * 1e6)) / 8;
         sc->made.difference += stats.difference;
         sc->made.moving += stats.moving;
         for (unsigned i = 0; i < G2_INTERP_PARTS; i++)
            sc->made.part_ms[i] += stats.part_ms[i];
      }
   }
   const int64_t t0 = os_time_get_nano();
   const VkResult result = real_AcquireNextImage(sc->device, sc->handle, timeout_ns, slot->acquired,
                                                 VK_NULL_HANDLE, &sc->spare);
   sc->acquire_ns += os_time_get_nano() - t0;
   if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR)
      sc->spare = UINT32_MAX;
   return sc->spare != UINT32_MAX;
}

/* Presents a generated frame ahead of the application's. False: nothing was presented and the
 * application's semaphores are untouched. */
static bool
fg_generate(struct fg_swapchain *sc, VkQueue queue, const VkPresentInfoKHR *info, VkResult *result)
{
   VK_FROM_HANDLE(vk_queue, vk_queue, queue);
   const struct vk_device_dispatch_table *t = fg_table(sc->device);

   if (!sc->generate || sc->failed || sc->previous == UINT32_MAX || info->waitSemaphoreCount > 8 ||
       !sc->refresh_ns || sc->refresh_ns > FG_SLOWEST_REFRESH_NS ||
       os_time_get_nano() < sc->break_end_ns || sc->fast || sc->trying)
      return false;
   if (!sc->ready) {
      sc->ready = fg_make_objects(sc, queue, vk_queue->queue_family_index);
      if (!sc->ready) {
         mesa_logw("panvk framegen: no objects, not generating");
         sc->failed = true;
         return false;
      }
   }

   if (!fg_acquire(sc, 8000000ull))
      return false;

   const unsigned slot_index = sc->next_slot;
   struct fg_slot *slot = &sc->slots[slot_index];
   const uint32_t spare = sc->spare;
   const int64_t t0 = os_time_get_nano();
   VkResult r = fg_record(sc, slot_index, info->pImageIndices[0], spare);
   if (r != VK_SUCCESS) {
      /* The spare image is lost to the swapchain; so is the chance to go on. */
      mesa_logw("panvk framegen: recording failed (%d), not generating any more", r);
      sc->failed = true;
      return false;
   }

   VkSemaphoreSubmitInfo waits[9];
   uint32_t wait_count = 0;
   waits[wait_count++] = (VkSemaphoreSubmitInfo){
      .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
      .semaphore = slot->acquired,
      .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
   };
   for (uint32_t i = 0; i < info->waitSemaphoreCount; i++)
      waits[wait_count++] = (VkSemaphoreSubmitInfo){
         .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
         .semaphore = info->pWaitSemaphores[i],
         .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
      };
   const VkSemaphoreSubmitInfo signals[2] = {
      {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, .semaphore = slot->drawn_generated,
       .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT},
      {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, .semaphore = slot->drawn_real,
       .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT},
   };
   const VkCommandBufferSubmitInfo cmd = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
      .commandBuffer = slot->cmd,
   };
   const VkSubmitInfo2 submit = {
      .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
      .waitSemaphoreInfoCount = wait_count,
      .pWaitSemaphoreInfos = waits,
      .commandBufferInfoCount = 1,
      .pCommandBufferInfos = &cmd,
      .signalSemaphoreInfoCount = 2,
      .pSignalSemaphoreInfos = signals,
   };
   r = t->QueueSubmit2(queue, 1, &submit, slot->fence);
   if (r != VK_SUCCESS) {
      mesa_logw("panvk framegen: the submission failed (%d), not generating any more", r);
      sc->failed = true;
      *result = r;
      return true;
   }
   sc->submit_ns += os_time_get_nano() - t0;
   slot->pending = true;
   sc->next_slot = (slot_index + 1) % FG_SLOTS;
   sc->spare = UINT32_MAX;

   const VkPresentInfoKHR generated = {
      .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
      .waitSemaphoreCount = 1,
      .pWaitSemaphores = &slot->drawn_generated,
      .swapchainCount = 1,
      .pSwapchains = &sc->handle,
      .pImageIndices = &spare,
   };
   /* The soonest the generated frame can be on screen: drawn, then two refreshes to compose it. */
   const int64_t soonest = t0 + sc->draw_ns + 2 * sc->refresh_ns;
   if (sc->paced)
      fg_show_from(sc, soonest);
   const int64_t t1 = os_time_get_nano();
   const VkResult first = real_QueuePresent(queue, &generated);
   VkPresentInfoKHR real = *info;
   real.waitSemaphoreCount = 1;
   real.pWaitSemaphores = &slot->drawn_real;
   if (sc->paced)
      fg_show_from(sc, soonest + sc->interval_ns / 2);
   *result = real_QueuePresent(queue, &real);
   const int64_t t2 = os_time_get_nano();
   fg_watch_held(sc, t2, t2 - t1);
   sc->generated++;
   if (first < 0) {
      /* The loader retired the swapchain over it, which is all that the second one was told. */
      *result = first;
      if (info->pResults)
         info->pResults[0] = first;
   }
   if (*result >= 0)
      fg_acquire(sc, 0);
   return true;
}

/* Presents the application's frame with the overlay drawn on it. False: nothing was presented and the
 * application's semaphores are untouched. */
static bool
fg_present_hud(struct fg_swapchain *sc, VkQueue queue, const VkPresentInfoKHR *info, VkResult *result)
{
   VK_FROM_HANDLE(vk_queue, vk_queue, queue);
   const struct vk_device_dispatch_table *t = fg_table(sc->device);

   if (sc->retired || sc->hud_failed || !fg_hud_level() || info->waitSemaphoreCount > 8)
      return false;
   if (!sc->ready) {
      sc->ready = fg_make_objects(sc, queue, vk_queue->queue_family_index);
      if (!sc->ready) {
         mesa_logw("panvk hud: no objects, no overlay");
         sc->hud_failed = sc->failed = true;
         return false;
      }
   }
   if (!sc->hud)
      return false;

   struct fg_hud_slot *slot = &sc->hud_slots[sc->next_hud_slot];
   if (slot->pending) {
      if (t->WaitForFences(sc->device, 1, &slot->fence, VK_TRUE, 100000000ull) != VK_SUCCESS)
         return false;
      t->ResetFences(sc->device, 1, &slot->fence);
      slot->pending = false;
   }
   const VkCommandBufferBeginInfo begin = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
   };
   VkResult r = t->ResetCommandBuffer(slot->cmd, 0);
   if (r == VK_SUCCESS)
      r = t->BeginCommandBuffer(slot->cmd, &begin);
   if (r == VK_SUCCESS) {
      panvk_g2_hud_record(sc->hud, slot->cmd, sc->images[info->pImageIndices[0]]);
      r = t->EndCommandBuffer(slot->cmd);
   }
   if (r != VK_SUCCESS) {
      mesa_logw("panvk hud: recording failed (%d), no overlay any more", r);
      sc->hud_failed = true;
      return false;
   }

   VkSemaphoreSubmitInfo waits[8];
   for (uint32_t i = 0; i < info->waitSemaphoreCount; i++)
      waits[i] = (VkSemaphoreSubmitInfo){
         .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
         .semaphore = info->pWaitSemaphores[i],
         .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
      };
   const VkSemaphoreSubmitInfo signal = {
      .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
      .semaphore = slot->drawn,
      .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
   };
   const VkCommandBufferSubmitInfo cmd = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
      .commandBuffer = slot->cmd,
   };
   const VkSubmitInfo2 submit = {
      .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
      .waitSemaphoreInfoCount = info->waitSemaphoreCount,
      .pWaitSemaphoreInfos = waits,
      .commandBufferInfoCount = 1,
      .pCommandBufferInfos = &cmd,
      .signalSemaphoreInfoCount = 1,
      .pSignalSemaphoreInfos = &signal,
   };
   r = t->QueueSubmit2(queue, 1, &submit, slot->fence);
   if (r != VK_SUCCESS) {
      mesa_logw("panvk hud: the submission failed (%d), no overlay any more", r);
      sc->hud_failed = true;
      *result = r;
      return true;
   }
   slot->pending = true;
   sc->next_hud_slot = (sc->next_hud_slot + 1) % FG_SLOTS;

   VkPresentInfoKHR ours = *info;
   ours.waitSemaphoreCount = 1;
   ours.pWaitSemaphores = &slot->drawn;
   *result = real_QueuePresent(queue, &ours);
   return true;
}

static const char *
fg_mode_name(const struct fg_swapchain *sc)
{
#ifdef PANVK_G2_LSFG
   if (sc->lsfg)
      return "LSFG";
#endif
   return sc->interp ? "INTERP" : "REPEAT";
}

/* The overlay's text, from the frames since the last time, every half second. */
static void
fg_hud_update(struct fg_swapchain *sc, int64_t now)
{
   if (!sc->hud)
      return;
   if (sc->hud_last_ns) {
      const int64_t interval = now - sc->hud_last_ns;
      sc->hud_max_ns = MAX2(sc->hud_max_ns, interval);
   }
   sc->hud_last_ns = now;
   if (!sc->hud_start_ns) {
      sc->hud_start_ns = now;
      sc->hud_frames = sc->frames;
      sc->hud_generated = sc->generated;
      sc->hud_max_ns = 0;
      return;
   }
   const int64_t time = now - sc->hud_start_ns;
   if (time < 500000000ll)
      return;
   const double secs = time / 1e9;
   const uint64_t frames = sc->frames - sc->hud_frames;
   const uint64_t generated = sc->generated - sc->hud_generated;
   const double fps = frames / secs;
   char text[160];
   int n = generated ? snprintf(text, sizeof(text), "FPS %.1f > %.1f\n", fps, (frames + generated) / secs)
                     : snprintf(text, sizeof(text), "FPS %.1f\n", fps);
   if (fg_hud_level() >= 2) {
      n += snprintf(text + n, sizeof(text) - n, "FRAME %.1f MS MAX %.1f\n", frames ? time / 1e6 / frames : 0.0,
                    sc->hud_max_ns / 1e6);
      if (generated)
         n += snprintf(text + n, sizeof(text) - n, "%s %.2f MS\n", fg_mode_name(sc), sc->draw_ns / 1e6);
      else if (sc->generate)
         n += snprintf(text + n, sizeof(text) - n, "%s PAUSED\n", fg_mode_name(sc));
      VkRefreshCycleDurationGOOGLE cycle = {0};
      if (real_GetRefreshCycleDuration(sc->device, sc->handle, &cycle) == VK_SUCCESS && cycle.refreshDuration)
         n += snprintf(text + n, sizeof(text) - n, "%.0f HZ", 1e9 / cycle.refreshDuration);
      if (fg_fps_limit())
         n += snprintf(text + n, sizeof(text) - n, " LIMIT %d", fg_fps_limit());
   }
   panvk_g2_hud_text(sc->hud, text);
   sc->hud_start_ns = now;
   sc->hud_frames = sc->frames;
   sc->hud_generated = sc->generated;
   sc->hud_max_ns = 0;
}

/* PANVK_G2_FPS_LIMIT: holds the application's present until it is due, so that presents come evenly spaced however
 * long each frame took (frame generation places its frames from the time of the present). */
static void
fg_limit(void)
{
   static int64_t due;
   const int limit = fg_fps_limit();
   if (!limit)
      return;
   const int64_t interval = 1000000000ll / limit;
   int64_t now = os_time_get_nano();
   int64_t next = p_atomic_read(&due);
   /* Behind by more than a frame: start again from now instead of catching up. */
   if (!next || now - next > interval)
      next = now;
   if (next > now)
      os_time_nanosleep_until(next);
   p_atomic_set(&due, next + interval);
}

/* The application's own calls: how long the screen keeps it waiting. */
static VKAPI_ATTR VkResult VKAPI_CALL
fg_AcquireNextImage(VkDevice device, VkSwapchainKHR swapchain, uint64_t timeout,
                    VkSemaphore semaphore, VkFence fence, uint32_t *index)
{
   const int64_t t0 = os_time_get_nano();
   const VkResult result = real_AcquireNextImage(device, swapchain, timeout, semaphore, fence, index);
   struct fg_swapchain *sc = fg_find(swapchain);
   if (sc)
      p_atomic_add(&sc->window_waiting_ns, os_time_get_nano() - t0);
   return result;
}

static VKAPI_ATTR VkResult VKAPI_CALL
fg_QueuePresent(VkQueue queue, const VkPresentInfoKHR *info)
{
   struct fg_swapchain *sc = info->swapchainCount == 1 ? fg_find(info->pSwapchains[0]) : NULL;
   for (uint32_t i = 0; info->swapchainCount > 1 && i < info->swapchainCount; i++) {
      struct fg_swapchain *other = fg_find(info->pSwapchains[i]);
      if (other)
         other->previous = UINT32_MAX;
   }
   if (!sc) {
      static uint64_t presents;
      static int64_t last;
      const uint64_t n = __atomic_add_fetch(&presents, 1, __ATOMIC_RELAXED);
      if (n % 600 == 1) {
         const int64_t now = os_time_get_nano();
         mesa_logi("panvk framegen: present %llu passed on, %.1f/s", (unsigned long long)n,
                   last ? 600 / ((now - last) / 1e9) : 0.0);
         last = now;
      }
      fg_limit();
      return real_QueuePresent(queue, info);
   }

   VkResult result;
   fg_limit();

   VkPresentTimeGOOGLE time;
   const VkPresentTimesInfoGOOGLE times = {
      .sType = VK_STRUCTURE_TYPE_PRESENT_TIMES_INFO_GOOGLE,
      .pNext = info->pNext,
      .swapchainCount = 1,
      .pTimes = &time,
   };
   VkPresentInfoKHR timed = *info;
   if (fg_pace_mode() != FG_PACE_OFF && !sc->generate && sc->window &&
       !vk_find_struct_const(info->pNext, PRESENT_TIMES_INFO_GOOGLE)) {
      const int64_t t0 = os_time_get_nano();
      fg_pace(sc, &time);
      sc->pace_in_ns += os_time_get_nano() - t0;
      timed.pNext = &times;
      info = &timed;
   }
   if (sc->only_paced) {
      const int64_t t0 = os_time_get_nano();
      result = real_QueuePresent(queue, info);
      sc->pace_present_ns += os_time_get_nano() - t0;
      if (result < 0)
         fg_retire(sc);
      return result;
   }
   if (sc->generate && !sc->failed)
      fg_watch_refresh(sc);
   const int64_t t0 = os_time_get_nano();
   fg_measure_interval(sc, t0);
   fg_watch_room(sc, t0);
   fg_hud_update(sc, t0);
   if (!fg_generate(sc, queue, info, &result)) {
      if (sc->paced)
         fg_show_from(sc, NATIVE_WINDOW_TIMESTAMP_AUTO);
      if (!fg_present_hud(sc, queue, info, &result))
         result = real_QueuePresent(queue, info);
      sc->skipped++;
   }
   const int64_t presenting_ns = os_time_get_nano() - t0;
   sc->present_ns += presenting_ns;
   sc->window_waiting_ns += presenting_ns;
   sc->frames++;
   if (result < 0)
      fg_retire(sc);
   else if (!sc->failed)
      sc->previous = info->pImageIndices[0];
   fg_report(sc);
   return result;
}

/* The loader's table (frameworks/native/vulkan/libvulkan/driver_gen.cpp, g_proc_hooks):
 * struct { const char *name; enum type; enum extension; PFN proc; PFN checked_proc; }. */
struct loader_entry {
   const char *name;
   uint32_t type, extension;
   void *proc, *checked_proc;
};

struct loader_image {
   uintptr_t address, base;
   const ElfW(Phdr) *phdr;
   unsigned phnum;
};

static int
fg_find_loader(struct dl_phdr_info *info, size_t size, void *data)
{
   struct loader_image *image = data;
   for (unsigned i = 0; i < info->dlpi_phnum; i++) {
      const ElfW(Phdr) *p = &info->dlpi_phdr[i];
      if (p->p_type == PT_LOAD && image->address - info->dlpi_addr - p->p_vaddr < p->p_memsz) {
         image->base = info->dlpi_addr;
         image->phdr = info->dlpi_phdr;
         image->phnum = info->dlpi_phnum;
         return 1;
      }
   }
   return 0;
}

/* Bytes left in the image's segment at this address, 0 outside or without all of the flags. */
static size_t
fg_segment_left(const struct loader_image *image, uintptr_t address, unsigned flags)
{
   for (unsigned i = 0; i < image->phnum; i++) {
      const ElfW(Phdr) *p = &image->phdr[i];
      const uintptr_t start = image->base + p->p_vaddr;
      if (p->p_type == PT_LOAD && (p->p_flags & flags) == flags && address - start < p->p_memsz)
         return start + p->p_memsz - address;
   }
   return 0;
}

void
panvk_g2_framegen_hook_loader(const void *caller)
{
   static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
   static bool done;
   struct hook {
      const char *name;
      void *ours;
      void **real;
      struct loader_entry *entry;
   } hooks[] = {
      {"vkCreateAndroidSurfaceKHR", fg_CreateAndroidSurface, (void **)&real_CreateAndroidSurface},
      {"vkDestroySurfaceKHR", fg_DestroySurface, (void **)&real_DestroySurface},
      {"vkCreateSwapchainKHR", fg_CreateSwapchain, (void **)&real_CreateSwapchain},
      {"vkDestroySwapchainKHR", fg_DestroySwapchain, (void **)&real_DestroySwapchain},
      {"vkGetSwapchainImagesKHR", NULL, (void **)&real_GetSwapchainImages},
      {"vkAcquireNextImageKHR", fg_AcquireNextImage, (void **)&real_AcquireNextImage},
      {"vkQueuePresentKHR", fg_QueuePresent, (void **)&real_QueuePresent},
      {"vkGetRefreshCycleDurationGOOGLE", NULL, (void **)&real_GetRefreshCycleDuration},
      {"vkGetPastPresentationTimingGOOGLE", NULL, (void **)&real_GetPastPresentationTiming},
   };

   if (fg_mode() <= FG_OFF && !fg_hud_level() && !fg_fps_limit() && fg_pace_mode() == FG_PACE_OFF)
      return;
   pthread_mutex_lock(&lock);
   if (done)
      goto out;

   struct loader_image image = {.address = (uintptr_t)caller};
   if (!dl_iterate_phdr(fg_find_loader, &image)) {
      mesa_logw("panvk framegen: nothing known at the caller's address, not hooked");
      goto out;
   }

   const ElfW(Phdr) *relro = NULL;
   for (unsigned i = 0; i < image.phnum; i++)
      if (image.phdr[i].p_type == PT_GNU_RELRO)
         relro = &image.phdr[i];
   if (!relro)
      goto missing;
   const uintptr_t start = image.base + relro->p_vaddr;
   for (uintptr_t at = ALIGN_POT(start, 8);
        at + sizeof(struct loader_entry) <= start + relro->p_filesz; at += 8) {
      struct loader_entry *e = (struct loader_entry *)at;
      const size_t left = fg_segment_left(&image, (uintptr_t)e->name, PF_R);
      if (!left || e->type > 2 || e->extension > 255 ||
          !fg_segment_left(&image, (uintptr_t)e->proc, PF_X) ||
          (e->checked_proc && !fg_segment_left(&image, (uintptr_t)e->checked_proc, PF_X)))
         continue;
      for (unsigned i = 0; i < ARRAY_SIZE(hooks); i++) {
         const size_t length = strlen(hooks[i].name) + 1;
         if (left >= length && !memcmp(e->name, hooks[i].name, length)) {
            if (hooks[i].entry)
               goto missing; /* twice: not the table we think it is */
            hooks[i].entry = e;
         }
      }
   }
   for (unsigned i = 0; i < ARRAY_SIZE(hooks); i++)
      if (!hooks[i].entry)
         goto missing;

   const uintptr_t page = sysconf(_SC_PAGESIZE);
   const uintptr_t first = start & ~(page - 1);
   const size_t size = ALIGN_POT(start + relro->p_memsz, page) - first;
   if (mprotect((void *)first, size, PROT_READ | PROT_WRITE)) {
      mesa_logw("panvk framegen: the loader's table cannot be written, not hooked");
      goto out;
   }
   for (unsigned i = 0; i < ARRAY_SIZE(hooks); i++) {
      *hooks[i].real = hooks[i].entry->proc;
      if (hooks[i].ours)
         hooks[i].entry->proc = hooks[i].ours;
   }
   mprotect((void *)first, size, PROT_READ);
   done = true;
   mesa_logi("panvk framegen: hooked the loader at %p, mode %d", (void *)image.base,
             fg_mode());
   goto out;

missing:
   mesa_logw("panvk framegen: the loader's table was not found, not hooked");
out:
   pthread_mutex_unlock(&lock);
}
