/*
 * Copyright 2026 mali-g2-project
 * SPDX-License-Identifier: MIT
 */

#ifndef PANVK_G2_PACE_H
#define PANVK_G2_PACE_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* PANVK_G2_PACE: when to show each frame, for an application that makes about <rate> frames a second on a screen that
 * refreshes two or more times as often. Shown as soon as it is ready, a frame that took 2 ms more than the one before can be a
 * refresh late, and the next one is then on time again: 25 and 8 ms instead of 16 and 16, with not one frame lost. Here a late
 * frame moves all that follow by the refresh it took, and from then on there is that much room for the next slow one. What is
 * too much room, or was never needed for 10 s, is given back.
 *
 * With one refresh a frame there is nothing to even out. A frame that waits keeps its image, and an application without a free
 * one stands still, so frames never wait long.
 *
 * Nothing in here waits; the caller hands the time to the window. All times in ns on one clock. Also built into
 * tools/analysis/pacesim.c. */

#define G2_PACE_FRAMES      16
#define G2_PACE_CALM_FRAMES 600
#define G2_PACE_RESTART_NS  100000000ll
/* The compositor takes a frame 10 ms before it shows it, and Kirby's are finished 3 to 13 ms after the present. */
#define G2_PACE_LEAD_NS     20000000ll
#define G2_PACE_LEAD_MIN_NS 16000000ll
#define G2_PACE_LEAD_MAX_NS 26000000ll

struct g2_pace {
   /* 0: nothing to do on this screen, or not known yet. */
   int64_t frame_ns;
   int64_t refresh_ns;
   /* A time at which the screen refreshed. */
   int64_t grid_ns;
   /* From the present until the frame can be on screen: the GPU's work and the compositor's. */
   int64_t lead_ns;
   /* When the last frame is to be on screen, 0 for none. */
   int64_t planned_ns;
   int64_t least_room_ns;
   unsigned calm_frames, clean_frames;
   uint32_t id, raised_id;
   int64_t planned[G2_PACE_FRAMES];
   /* For the log: frames shown later than planned, moves to a later and to an earlier refresh. */
   unsigned missed, later, earlier;
};

static inline void
g2_pace_calm(struct g2_pace *p)
{
   p->calm_frames = 0;
   p->least_room_ns = INT64_MAX;
}

static inline void
g2_pace_set_refresh(struct g2_pace *p, int64_t refresh_ns, unsigned rate)
{
   /* The system measures it, so it is never quite the same. */
   const int64_t change = refresh_ns - p->refresh_ns;
   if (p->frame_ns && change * 50 < p->refresh_ns && change * 50 > -p->refresh_ns) {
      p->frame_ns = (p->frame_ns + p->refresh_ns / 2) / p->refresh_ns * refresh_ns;
      p->refresh_ns = refresh_ns;
      return;
   }
   if (refresh_ns == p->refresh_ns)
      return;
   const int64_t want = 1000000000ll / rate;
   const int64_t n = refresh_ns > 0 ? (want + refresh_ns / 2) / refresh_ns : 0;
   const int64_t off = n * refresh_ns - want;
   p->refresh_ns = refresh_ns;
   p->frame_ns = n >= 2 && off * 25 < want && off * 25 > -want ? n * refresh_ns : 0;
   p->planned_ns = p->grid_ns = 0;
   /* Kept from the last time: the screen may go up and down every few seconds. */
   if (!p->lead_ns)
      p->lead_ns = G2_PACE_LEAD_NS;
   p->clean_frames = 0;
   g2_pace_calm(p);
}

/* The first refresh at or after a time. */
static inline int64_t
g2_pace_refresh_from(const struct g2_pace *p, int64_t time)
{
   const int64_t past = (time - p->grid_ns) % p->refresh_ns;
   return past == 0 ? time : past > 0 ? time + p->refresh_ns - past : time - past;
}

/* A frame is presented now. Returns the time from which the screen may show it, 0 for any time. */
static inline int64_t
g2_pace_present(struct g2_pace *p, int64_t now)
{
   p->id++;
   p->planned[p->id % G2_PACE_FRAMES] = 0;
   /* Without a refresh seen there is no saying when the next one is. */
   if (!p->frame_ns || !p->grid_ns)
      return 0;

   const int64_t soonest = g2_pace_refresh_from(p, now + p->lead_ns);
   int64_t next = g2_pace_refresh_from(p, p->planned_ns + p->frame_ns - p->refresh_ns / 2);
   if (!p->planned_ns || soonest - next > G2_PACE_RESTART_NS) {
      next = soonest;
      g2_pace_calm(p);
   } else if (soonest > next) {
      next = soonest;
      p->later++;
      g2_pace_calm(p);
   } else {
      const int64_t room = next - (now + p->lead_ns);
      if (room < p->least_room_ns)
         p->least_room_ns = room;
      p->calm_frames++;
      const bool unused = p->calm_frames >= G2_PACE_CALM_FRAMES && p->least_room_ns > p->refresh_ns * 5 / 4;
      if (unused || room > p->frame_ns) {
         next -= p->refresh_ns;
         p->earlier++;
         g2_pace_calm(p);
      } else if (p->calm_frames >= G2_PACE_CALM_FRAMES) {
         g2_pace_calm(p);
      }
   }
   p->planned_ns = next;
   p->planned[p->id % G2_PACE_FRAMES] = next;
   /* Half a refresh of tolerance both ways. */
   return next - p->refresh_ns / 2;
}

/* The frame presented as <id> came on screen at this time. */
static inline void
g2_pace_shown(struct g2_pace *p, uint32_t id, int64_t time)
{
   if (!p->frame_ns || time <= 0)
      return;
   p->grid_ns = time;
   const int64_t planned = p->id - id < G2_PACE_FRAMES ? p->planned[id % G2_PACE_FRAMES] : 0;
   if (!planned)
      return;
   if (time - planned > p->refresh_ns / 2) {
      p->missed++;
      p->clean_frames = 0;
      /* It takes some frames to hear of it: one slow stretch counts once. */
      if (p->raised_id && (int32_t)(id - p->raised_id) < G2_PACE_FRAMES)
         return;
      p->raised_id = p->id;
      p->lead_ns += p->refresh_ns / 4;
      if (p->lead_ns > G2_PACE_LEAD_MAX_NS)
         p->lead_ns = G2_PACE_LEAD_MAX_NS;
   } else if (++p->clean_frames >= G2_PACE_CALM_FRAMES) {
      p->clean_frames = 0;
      p->lead_ns -= p->refresh_ns / 8;
      if (p->lead_ns < G2_PACE_LEAD_MIN_NS)
         p->lead_ns = G2_PACE_LEAD_MIN_NS;
   }
}

#endif
