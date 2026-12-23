/* What the screen shows of recorded presents, as they are and spaced by the driver's own code (panvk_g2_pace.h).
 *
 * build: cc -O2 -I../../driver/src/panfrost/vulkan pacesim.c -o pacesim -lm      usage: pacesim [refresh Hz=120] [images=6] [GPU jitter ms=5] < present times in ms, one a line
 * The compositor shows a frame at the first refresh that comes at least one refresh after the GPU has finished it, not before
 * the time asked for, one frame a refresh. The GPU takes so many ms after the present and a few more at random, the screen
 * runs 0.02% fast, and what it showed is known five frames later (the loader's MIN_NUM_FRAMES_AGO). mailbox: a frame that is ready replaces one not shown yet.
 * A frame needs an image: it is presented no sooner than the one <images> before it has left the screen, and all that follow
 * are later by half of that wait (a guess: some of it is caught up). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "panvk_g2_pace.h"

#define N 100000
static int64_t at[N], shown[N];
static uint32_t rng = 1;
static int images = 6;
static double fps;
static double rnd(void) { rng = rng * 1664525u + 1013904223u; return (rng >> 8) / 16777216.0; }

static void run(const char *name, int n, double hz, int pace, double gpu, double give_gpu)
{
   int late = 0, early = 0, total = 0, dropped = 0, waited = 0, engaged = 0;
   double lag = 0, span = 0;
   for (int phase = 0; phase < 8; phase++) {
      const int64_t r = 1e9 / hz * 0.9998, p0 = r * phase / 8;
      struct g2_pace p = {.images = images};
      g2_pace_set_refresh(&p, llround(1e9 / hz));
      int fed = 0;
      int64_t last = 0, behind = 0;
      rng = 7 + phase;
      for (int i = 0; i < n; i++) {
         int64_t now = at[i] + behind;
         if (i >= images && shown[i - images + 1] > now) { behind += (shown[i - images + 1] - now) / 2; now = shown[i - images + 1]; waited++; }
         else behind -= behind / 16;
         while (pace && fed + 5 < i && shown[fed] + 2 * r < now) { g2_pace_shown(&p, fed + 1, shown[fed]); fed++; }
         const int64_t from = pace ? g2_pace_present(&p, now) : 0;
         int64_t t = now + (int64_t)((gpu + rnd() * give_gpu) * 1e6) + r;
         if (from > t) t = from;
         int64_t v = p0 + ((t - p0) / r + 1) * r;
         if (v <= last) { if (from) v = last + r; else { v = last; dropped++; } }
         shown[i] = v;
         lag += (v - now) / 1e6;
         if (last && v > last) { const int d = llround((double)(v - last) / r), f = llround(hz / fps); total++; late += d > f; early += d < f; }
         last = v;
      }
      span += (last - shown[0]) / 1e9;
      engaged += p.placed > 0;
      if (pace && phase == 0) printf("   placed %u missed %u later %u earlier %u left alone again %u lead %.1f ms\n", p.placed, p.missed, p.later, p.earlier, p.left, p.lead_ns / 1e6);
   }
   if (pace) printf("   takes part in %d of 8 phases\n", engaged);
   printf("%-10s gpu %.0f..%.0f ms: long %5.2f%% short %5.2f%% dropped %.2f%% waited %.2f%% present to screen %.1f ms, %.2f/s\n", name, gpu, gpu + give_gpu, 100.0 * late / total,
          100.0 * early / total, 100.0 * dropped / (8.0 * n), 100.0 * waited / (8.0 * n), lag / (8.0 * n), (8.0 * (n - 1) - dropped) / span);
}

int main(int argc, char **argv)
{
   const double hz = argc > 1 ? atof(argv[1]) : 120;
   if (argc > 2) images = atoi(argv[2]);
   const double jitter = argc > 3 ? atof(argv[3]) : 5;
   double ms;
   int n = 0;
   while (n < N && scanf("%lf", &ms) == 1) at[n++] = ms * 1e6;
   if (n < 3) return 1;
   fps = (n - 1) * 1e9 / (at[n - 1] - at[0]);
   printf("%d presents, %.2f a second, screen %.0f Hz, %d images\n", n, (n - 1) * 1e9 / (at[n - 1] - at[0]), hz, images);
   for (int g = 3; g <= 13; g += 5) { run("as it is", n, hz, 0, g, jitter); run("spaced", n, hz, 1, g, jitter); }
   return 0;
}
