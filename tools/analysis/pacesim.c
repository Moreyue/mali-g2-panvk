/* What the screen shows of recorded presents, as they are and spaced by the driver's own code (panvk_g2_pace.h).
 *
 * build: cc -O2 -I../../driver/src/panfrost/vulkan pacesim.c -o pacesim -lm      usage: pacesim [refresh Hz=120] < present times in ms, one a line
 * The compositor shows a frame at the first refresh that comes at least one refresh after the GPU has finished it, not before
 * the time asked for, one frame a refresh. The GPU takes so many ms after the present and a few more at random, the screen
 * runs 0.02% fast, and what it showed is known five frames later (the loader's MIN_NUM_FRAMES_AGO). mailbox: a frame that is ready replaces one not shown yet. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "panvk_g2_pace.h"

#define N 100000
static int64_t at[N], shown[N];
static uint32_t rng = 1;
static double rnd(void) { rng = rng * 1664525u + 1013904223u; return (rng >> 8) / 16777216.0; }

static void run(const char *name, int n, double hz, int pace, double gpu, double give_gpu)
{
   int late = 0, early = 0, total = 0, dropped = 0;
   double lag = 0;
   for (int phase = 0; phase < 8; phase++) {
      const int64_t r = 1e9 / hz * 0.9998, p0 = r * phase / 8;
      struct g2_pace p = {0};
      g2_pace_set_refresh(&p, llround(1e9 / hz), 60);
      int fed = 0;
      int64_t last = 0;
      rng = 7 + phase;
      for (int i = 0; i < n; i++) {
         while (pace && fed + 5 < i && shown[fed] + 2 * r < at[i]) { g2_pace_shown(&p, fed + 1, shown[fed]); fed++; }
         const int64_t from = pace ? g2_pace_present(&p, at[i]) : 0;
         int64_t t = at[i] + (int64_t)((gpu + rnd() * give_gpu) * 1e6) + r;
         if (from > t) t = from;
         int64_t v = p0 + ((t - p0) / r + 1) * r;
         if (v <= last) { if (pace) v = last + r; else { v = last; dropped++; } }
         shown[i] = v;
         lag += (v - at[i]) / 1e6;
         if (last && v > last) { const int d = llround((double)(v - last) / r), f = llround(hz / 60); total++; late += d > f; early += d < f; }
         last = v;
      }
      if (pace && phase == 0) printf("   missed %u later %u earlier %u lead %.1f ms\n", p.missed, p.later, p.earlier, p.lead_ns / 1e6);
   }
   printf("%-10s gpu %.0f..%.0f ms: long %5.2f%% short %5.2f%% dropped %.2f%% present to screen %.1f ms\n", name, gpu, gpu + give_gpu, 100.0 * late / total,
          100.0 * early / total, 100.0 * dropped / (8.0 * n), lag / (8.0 * n));
}

int main(int argc, char **argv)
{
   const double hz = argc > 1 ? atof(argv[1]) : 120;
   double ms;
   int n = 0;
   while (n < N && scanf("%lf", &ms) == 1) at[n++] = ms * 1e6;
   if (n < 3) return 1;
   printf("%d presents, %.2f a second, screen %.0f Hz\n", n, (n - 1) * 1e9 / (at[n - 1] - at[0]), hz);
   for (int g = 3; g <= 13; g += 5) { run("as it is", n, hz, 0, g, 5); run("spaced", n, hz, 1, g, 5); }
   return 0;
}
