/*
 * Copyright 2026 mali-g2-project
 * SPDX-License-Identifier: MIT
 */

#ifndef PANVK_G2_PACE_H
#define PANVK_G2_PACE_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* PANVK_G2_PACE: when to show each frame, for an application that makes a frame every second refresh of the screen, or every
 * third and so on. Shown as soon as it is ready, a frame that took 2 ms more than the one before can be a refresh late, and
 * the next one is then on time again: 25 and 8 ms instead of 16 and 16, with not one frame lost. Here a late frame moves all
 * that follow by the refresh it took, and from then on there is that much room for the next slow one. What is too much room,
 * or was never needed for some seconds, is given back.
 *
 * Nothing is known about the application. Its rate is measured, and its frames are left alone until some come too short on
 * screen: only those can be evened out. They are also left alone with one refresh a frame, at a rate that does not fit the
 * screen, and with few images: a frame that waits keeps its image, and an application without a free one stands still.
 *
 * Nothing in here waits; the caller hands the time to the window. All times in ns on one clock. Also built into
 * tools/analysis/pacesim.c. */

#define G2_PACE_FRAMES      16
#define G2_PACE_BLOCK       120
#define G2_PACE_SHORT       3
#define G2_PACE_CALM_FRAMES 600
#define G2_PACE_RESTART_NS  100000000ll
#define G2_PACE_ROOM_NS     17000000ll

struct g2_pace {
   /* The rate asked for, 0 to find it out. */
   unsigned rate;
   /* Images of the swapchain. */
   unsigned images;
   /* Time from one present to the next, averaged over a block of frames, 0 for not known. */
   int64_t interval_ns;
   int64_t block_ns, last_present_ns;
   unsigned block_frames, block_short;
   /* Uneven frames were seen at this rate. */
   bool wanted;
   /* What a frame is to take, a whole number of refreshes. 0: nothing to do on this screen, or not known yet. */
   int64_t frame_ns;
   int64_t refresh_ns;
   /* A time at which the screen refreshed. */
   int64_t grid_ns;
   /* From the present until the frame can be on screen: the GPU's work and the compositor's. */
   int64_t lead_ns, lead_min_ns, lead_max_ns;
   /* The longest a frame may wait beyond that, and the most the two may be together with this many images. */
   int64_t room_ns, hold_ns;
   /* When the last frame is to be on screen, 0 for none. */
   int64_t planned_ns;
   int64_t least_room_ns;
   unsigned calm_frames, clean_frames;
   uint32_t id, raised_id, shown_id;
   int64_t shown_ns;
   int64_t planned[G2_PACE_FRAMES];
   /* For the log: frames placed, shown later than planned, moves to a later and to an earlier refresh. */
   unsigned placed, missed, later, earlier;
};

static inline void
g2_pace_calm(struct g2_pace *p)
{
   p->calm_frames = 0;
   p->least_room_ns = INT64_MAX;
}

/* Whether a time is within so many percent of another. */
static inline bool
g2_pace_near(int64_t a, int64_t b, int percent)
{
   return (a - b) * 100 < b * percent && (b - a) * 100 < b * percent;
}

/* What a frame is to take on this screen. */
static inline void
g2_pace_choose(struct g2_pace *p)
{
   const int64_t r = p->refresh_ns;
   const int64_t want = p->rate ? 1000000000ll / p->rate : p->interval_ns;
   const int64_t n = r > 0 ? (want + r / 2) / r : 0;
   /* The measured rate is that of an application that may not quite keep up, and must fit better to begin than to go on. */
   const bool fits = n >= 2 && g2_pace_near(want, n * r, p->rate ? 4 : p->wanted ? 10 : 6);
   int64_t frame = fits && (p->rate || p->wanted) ? n * r : 0;
   if (frame) {
      /* A frame moves by whole refreshes: with less room than that and some more it would go back and forth. */
      p->room_ns = frame < G2_PACE_ROOM_NS ? frame : G2_PACE_ROOM_NS;
      if (p->room_ns < r * 3 / 2)
         p->room_ns = r * 3 / 2;
      /* One image is on screen for the time of a frame, and the application needs one and now and then two. */
      p->hold_ns = (2 * (int64_t)p->images - 5) * frame / 2;
      if (p->lead_min_ns + p->room_ns > p->hold_ns)
         frame = 0;
      else if (p->lead_ns + p->room_ns > p->hold_ns)
         p->lead_ns = p->hold_ns - p->room_ns;
   }
   if (!fits)
      p->wanted = false;
   if (frame == p->frame_ns)
      return;
   p->frame_ns = frame;
   p->planned_ns = 0;
   p->clean_frames = 0;
   g2_pace_calm(p);
}

static inline void
g2_pace_set_refresh(struct g2_pace *p, int64_t refresh_ns)
{
   /* The system measures it, so it is never quite the same. */
   if (p->refresh_ns && g2_pace_near(refresh_ns, p->refresh_ns, 2)) {
      if (p->frame_ns)
         p->frame_ns = (p->frame_ns + p->refresh_ns / 2) / p->refresh_ns * refresh_ns;
      p->refresh_ns = refresh_ns;
      return;
   }
   if (refresh_ns == p->refresh_ns)
      return;
   p->refresh_ns = refresh_ns;
   p->grid_ns = p->shown_ns = 0;
   p->planned_ns = 0;
   p->block_short = 0;
   if (!refresh_ns) {
      p->frame_ns = 0;
      return;
   }
   /* The compositor takes a frame 10 ms before it shows it at 120 Hz and 15 ms before at 60 Hz, and one of Kirby's is finished
    * 3 to 13 ms after its present. */
   p->lead_min_ns = 7700000 + refresh_ns;
   p->lead_max_ns = 10000000 + refresh_ns * 2;
   if (p->lead_ns < p->lead_min_ns || p->lead_ns > p->lead_max_ns)
      p->lead_ns = 10000000 + refresh_ns * 6 / 5;
   /* A rate that does not fit this screen may fit the last one again soon. */
   const bool wanted = p->wanted;
   p->frame_ns = 0;
   g2_pace_choose(p);
   p->wanted = wanted;
}

/* The first refresh at or after a time. */
static inline int64_t
g2_pace_refresh_from(const struct g2_pace *p, int64_t time)
{
   const int64_t past = (time - p->grid_ns) % p->refresh_ns;
   return past == 0 ? time : past > 0 ? time + p->refresh_ns - past : time - past;
}

static inline void
g2_pace_measure(struct g2_pace *p, int64_t now)
{
   const int64_t interval = now - p->last_present_ns;
   const bool first = !p->last_present_ns;
   p->last_present_ns = now;
   if (first || interval > G2_PACE_RESTART_NS) {
      p->block_frames = p->block_short = 0;
      p->block_ns = 0;
      return;
   }
   p->block_ns += interval;
   if (++p->block_frames < G2_PACE_BLOCK)
      return;
   p->interval_ns = p->block_ns / p->block_frames;
   if (p->block_short >= G2_PACE_SHORT)
      p->wanted = true;
   p->block_frames = p->block_short = 0;
   p->block_ns = 0;
   if (p->refresh_ns)
      g2_pace_choose(p);
}

/* A frame is presented now. Returns the time from which the screen may show it, 0 for any time. */
static inline int64_t
g2_pace_present(struct g2_pace *p, int64_t now)
{
   p->id++;
   p->planned[p->id % G2_PACE_FRAMES] = 0;
   g2_pace_measure(p, now);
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
      if (unused || room > p->room_ns) {
         next -= p->refresh_ns;
         p->earlier++;
         g2_pace_calm(p);
      } else if (p->calm_frames >= G2_PACE_CALM_FRAMES) {
         g2_pace_calm(p);
      }
   }
   p->placed++;
   p->planned_ns = next;
   p->planned[p->id % G2_PACE_FRAMES] = next;
   /* Half a refresh of tolerance both ways. */
   return next - p->refresh_ns / 2;
}

/* The frame presented as <id> came on screen at this time. */
static inline void
g2_pace_shown(struct g2_pace *p, uint32_t id, int64_t time)
{
   if (time <= 0 || !p->refresh_ns)
      return;
   const int64_t planned = p->id - id < G2_PACE_FRAMES ? p->planned[id % G2_PACE_FRAMES] : 0;
   if (!planned && p->shown_ns && id == p->shown_id + 1 && p->interval_ns) {
      const int64_t r = p->refresh_ns;
      if ((time - p->shown_ns + r / 2) / r < (p->interval_ns + r / 2) / r)
         p->block_short++;
   }
   p->grid_ns = p->shown_ns = time;
   p->shown_id = id;
   if (!planned || !p->frame_ns)
      return;
   if (time - planned > p->refresh_ns / 2) {
      p->missed++;
      p->clean_frames = 0;
      /* It takes some frames to hear of it: one slow stretch counts once. */
      if (p->raised_id && (int32_t)(id - p->raised_id) < G2_PACE_FRAMES)
         return;
      p->raised_id = p->id;
      p->lead_ns += p->refresh_ns / 4;
      if (p->lead_ns > p->lead_max_ns)
         p->lead_ns = p->lead_max_ns;
      if (p->lead_ns > p->hold_ns - p->room_ns)
         p->lead_ns = p->hold_ns - p->room_ns;
   } else if (++p->clean_frames >= G2_PACE_CALM_FRAMES) {
      p->clean_frames = 0;
      p->lead_ns -= p->refresh_ns / 8;
      if (p->lead_ns < p->lead_min_ns)
         p->lead_ns = p->lead_min_ns;
   }
}

#endif
