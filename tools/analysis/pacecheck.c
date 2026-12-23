/* What must hold for the times of panvk_g2_pace.h whatever the application and the screen do: presents at rates that change, stops,
 * jitter, and a screen that goes between 120 and 60 Hz.
 *
 * build: cc -O2 -Wall -I../../driver/src/panfrost/vulkan pacecheck.c -o pacecheck -lm      usage: pacecheck [cases=2000] [seed=1]
 * - A time asked for is never further away than the most a frame may wait and the time it takes to get on screen (a picture that
 *   stands still is the worst that can happen).
 * - Times never go back by more than a refresh, except when the screen changes: there the first one may, which costs a frame at most.
 * Prints the first case that breaks a rule; exit code 1 if any did.
 * Also counts the cases in which an application that has become even, away from the time the compositor looks, is not left alone again.
 * That is no error: it stays even and is seen a little later. It happens when that time was learnt while the rate changed. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "panvk_g2_pace.h"

static uint32_t rng;
static double rnd(void) { rng = rng * 1664525u + 1013904223u; return (rng >> 8) / 16777216.0; }
#define M 4096

int main(int argc, char **argv)
{
   const int cases = argc > 1 ? atoi(argv[1]) : 2000, first = argc > 2 ? atoi(argv[2]) : 1;
   int far = 0, back = 0, stuck = 0, placed = 0, left = 0, ends = 0;
   double worst = 0;
   for (int c = first; c < first + cases; c++) {
      static int64_t shown[M];
      static const double rates[] = {30, 60, 120, 40, 20, 90, 200};
      rng = c * 7919u;
      struct g2_pace p = {.images = 5 + (int)(rnd() * 3)};
      const int fifo = rnd() < 0.5;
      double hz = rnd() < 0.7 ? 120 : 60;
      g2_pace_set_refresh(&p, llround(1e9 / hz));
      int64_t now = 1000000000, last_from = 0, last_shown = 0, grid = now;
      int fed = 0, i = 0, was_far = 0, was_back = 0;
      const int parts = 3 + (int)(rnd() * 5);
      for (int part = 0; part <= parts; part++) {
         /* The last part is an even application at 30, on whatever screen it is, long enough to be left alone. */
         const int calm = part == parts;
         if (rnd() < 0.5) { hz = hz == 120 ? 60 : 120; g2_pace_set_refresh(&p, llround(1e9 / hz)); grid = last_shown ? last_shown : now; last_from = 0; }
         const double rate = calm ? 30 : rates[(int)(rnd() * 7)], jitter = calm ? 0 : rnd() * 6;
         const int64_t r = llround(1e9 / hz), frame = llround(1e9 / rate);
         const int n = calm ? 120 * 200 : 100 + (int)(rnd() * 900);
         int64_t due = now;
         /* In the calm part a frame left alone is ready half a refresh away from the time the compositor looks. */
         if (calm) due = grid + (now - grid) / r * r + r * 5 / 2 - 6000000;
         for (int k = 0; k < n; k++, i++) {
            due += frame;
            now = due + (int64_t)(jitter * rnd() * 1e6);
            if (!calm && rnd() < 0.003) due += (int64_t)(rnd() * 3e8);
            if (fifo && i > 4 && shown[(i - 4) % M] > now) { due += shown[(i - 4) % M] - now; now = shown[(i - 4) % M]; }
            while (fed + 5 < i && shown[fed % M] + 2 * r < now) { g2_pace_shown(&p, fed + 1, shown[fed % M]); fed++; }
            const int64_t from = g2_pace_present(&p, now);
            if (from) {
               const double ahead = (from - now) / 1e6, most = (p.lead_ns + p.room_ns + r) / 1e6;
               if (ahead - most > worst) worst = ahead - most;
               if (ahead > most && !was_far++) { if (!far++) printf("case %d: %.0f ms ahead, %.0f allowed\n", c, ahead, most); }
               if (last_from && from < last_from - r / 4 - r && !was_back++) { if (!back++) printf("case %d: %.1f ms back\n", c, (last_from - from) / 1e6), was_back = 1; }
            }
            last_from = from;
            /* Done 6 ms after the present, and a refresh for the compositor. */
            int64_t t = now + 6000000 + r;
            if (from > t) t = from;
            int64_t v = grid + ((t - grid) / r + 1) * r;
            if (v <= last_shown) v = fifo ? last_shown + r : last_shown;
            shown[i % M] = last_shown = v;
         }
      }
      placed += p.placed > 0; left += p.left;
      if (p.frame_ns)
         stuck++;
      if (p.frame_ns && getenv("V"))
         printf("case %d: not left alone at the end, screen %.0f Hz, images %d, fifo %d, alone %.2f ms, waits for %u blocks\n", c, hz, p.images, fifo,
                p.alone_ns[p.refresh_ns > 12000000] / 1e6, p.away_wanted);
      ends++;
   }
   printf("%d cases, %d with frames placed, left alone again %d times: too far ahead %d (worst %.0f ms beyond), back %d, still placed at the end %d\n",
          cases, placed, left, far, worst, back, stuck);
   return far || back;
}
