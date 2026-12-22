/*
 * SPDX-License-Identifier: MIT
 *
 * PANVK_G2_VT_TRACK: which memory the fragment and compute subqueues touch, and whether a draw's
 * vertex/tiler work overlaps it (2.69 section 132).
 *
 * A barrier makes the vertex/tiler subqueue depend on everything the other two did before it.
 * The dependency only matters to a draw that reads memory they wrote, or writes memory they
 * touched. Whatever is not known counts as all of memory: work of earlier or secondary command
 * buffers, anything recorded on the compute subqueue that does not say what it writes, shaders
 * with global pointers, descriptors the CPU cannot read when the draw is recorded.
 */
#ifndef PANVK_G2_TRACK_H
#define PANVK_G2_TRACK_H

#include "panvk_buffer.h"
#include "panvk_cmd_buffer.h"
#include "panvk_cmd_desc_state.h"
#include "panvk_descriptor_set.h"
#include "panvk_g2_trace.h"
#include "panvk_image.h"
#include "panvk_image_view.h"
#include "panvk_shader.h"

#include "util/hash_table.h"

#if PAN_ARCH == 15

/* First of the ranges, which are sorted and lie apart, that ends at pos or after it. */
static inline uint32_t
g2_ranges_find(const struct g2_ranges *r, uint64_t pos)
{
   uint32_t a = 0, b = r->count;

   while (a < b) {
      const uint32_t m = (a + b) / 2;

      if (r->r[m].hi < pos)
         a = m + 1;
      else
         b = m;
   }
   return a;
}

static inline void
g2_ranges_add(struct g2_ranges *r, uint64_t lo, uint64_t hi)
{
   if (r->all || hi <= lo)
      return;

   uint8_t *hint = &r->hint[((lo >> 20) ^ (lo >> 24) ^ (lo >> 28)) % ARRAY_SIZE(r->hint)];
   if (*hint < r->count && lo >= r->r[*hint].lo && hi <= r->r[*hint].hi)
      return;

   uint32_t k = g2_ranges_find(r, lo);
   if (k < r->count && r->r[k].lo <= hi) {
      /* It touches this one, and maybe some after it: they become one. */
      if (lo < r->r[k].lo || hi > r->r[k].hi) {
         uint32_t e = k + 1;

         lo = MIN2(lo, r->r[k].lo);
         hi = MAX2(hi, r->r[k].hi);
         for (; e < r->count && r->r[e].lo <= hi; e++)
            hi = MAX2(hi, r->r[e].hi);
         r->r[k].lo = lo;
         r->r[k].hi = hi;
         if (e > k + 1) {
            memmove(&r->r[k + 1], &r->r[e], (r->count - e) * sizeof(r->r[0]));
            r->count -= e - (k + 1);
         }
         r->buf_gen[0] = r->buf_gen[1] = 0;
      }
   } else {
      if (r->count < G2_TRACK_RANGES) {
         memmove(&r->r[k + 1], &r->r[k], (r->count - k) * sizeof(r->r[0]));
         r->count++;
         r->r[k].lo = lo;
         r->r[k].hi = hi;
      } else if (k == r->count || (k && hi - r->r[k - 1].hi < r->r[k].lo - lo)) {
         /* Full: cover the gap to the nearer neighbour as well. */
         r->r[--k].hi = hi;
      } else {
         r->r[k].lo = lo;
      }
      r->buf_gen[0] = r->buf_gen[1] = 0;
   }
   *hint = k;
}

static inline bool
g2_ranges_hit(const struct g2_ranges *r, uint64_t lo, uint64_t hi)
{
   if (hi <= lo)
      return false;
   if (r->all)
      return true;
   const uint32_t k = g2_ranges_find(r, lo + 1);
   return k < r->count && r->r[k].lo < hi;
}

static inline bool
g2_ranges_empty(const struct g2_ranges *r)
{
   return !r->all && !r->count;
}

static inline void
g2_ranges_merge(struct g2_ranges *dst, const struct g2_ranges *src)
{
   if (src->all)
      dst->all = true;
   if (dst->all || !src->count)
      return;
   /* Into an empty set the adds would rebuild src entry by entry. */
   if (!dst->count) {
      memcpy(dst->r, src->r, src->count * sizeof(src->r[0]));
      dst->count = src->count;
      memcpy(dst->hint, src->hint, sizeof(dst->hint));
      dst->buf_gen[0] = dst->buf_gen[1] = 0;
      return;
   }
   for (uint32_t k = 0; k < src->count; k++)
      g2_ranges_add(dst, src->r[k].lo, src->r[k].hi);
}

static inline void
g2_ranges_clear(struct g2_ranges *r)
{
   r->all = false;
   r->count = 0;
   r->buf_gen[0] = r->buf_gen[1] = 0;
}

static inline bool
g2_ranges_overlap(const struct g2_ranges *a, const struct g2_ranges *b)
{
   if (g2_ranges_empty(a) || g2_ranges_empty(b))
      return false;
   if (a->all || b->all)
      return true;
   for (uint32_t k = 0; k < b->count; k++) {
      if (g2_ranges_hit(a, b->r[k].lo, b->r[k].hi))
         return true;
   }
   return false;
}

/* Whether the ranges overlap a buffer alive now: any (which 0) or one with a device address
 * (which 1). The answer is kept until either side changes. */
static inline bool
g2_ranges_hit_bufs(struct panvk_device *dev, struct g2_ranges *r, unsigned which)
{
   struct panvk_g2_buf_list *l = &dev->g2_bufs[which];

   if (r->all)
      return true;
   if (!r->count)
      return false;
   if (r->buf_gen[which] == p_atomic_read(&l->gen))
      return r->buf_hit[which];

   simple_mtx_lock(&l->lock);
   bool hit = false;
   for (uint32_t k = 0; k < r->count && !hit; k++)
      hit = panvk_g2_bufs_hit(l, r->r[k].lo, r->r[k].hi);
   r->buf_gen[which] = l->gen;
   r->buf_hit[which] = hit;
   simple_mtx_unlock(&l->lock);
   return hit;
}

/* The buffer a use refers to. False: unknown. An empty range means nothing is bound. */
static inline bool
g2_track_use_range(const struct panvk_descriptor_state *ds, const struct panvk_g2_mem_use *u,
                   uint32_t elem, uint64_t *lo, uint64_t *hi)
{
   const struct panvk_descriptor_set *set = u->set < MAX_SETS ? ds->sets[u->set] : NULL;
   const uint32_t idx = u->index + elem;

   *lo = *hi = 0;
   if (!set)
      return false;
   if (u->dyn) {
      if (idx >= MAX_DYNAMIC_BUFFERS)
         return false;
      *lo = set->dyn_bufs[idx].dev_addr + ds->dyn_buf_offsets[u->set][idx];
      *hi = *lo + align64(set->dyn_bufs[idx].size, 16);
      return true;
   }
   if (!set->descs.host || idx >= set->desc_count)
      return false;

   struct mali_buffer_packed packed;
   memcpy(&packed, (const uint8_t *)set->descs.host + (size_t)idx * PANVK_DESCRIPTOR_SIZE,
          sizeof(packed));
   pan_unpack(&packed, BUFFER, desc);
   *lo = desc.address;
   *hi = desc.address + desc.size;
   return true;
}

/* Adds what a shader writes to w and all it touches to a. */
static inline void
g2_track_add_shader(struct g2_ranges *w, struct g2_ranges *a,
                    const struct panvk_descriptor_state *ds,
                    const struct panvk_g2_mem_info *m)
{
   if (!m->valid || m->unknown_w)
      w->all = true;
   if (!m->valid || m->unknown_w || m->unknown_r || m->global_r)
      a->all = true;
   for (uint32_t k = 0; k < m->count; k++) {
      const struct panvk_g2_mem_use *u = &m->use[k];

      for (uint32_t e = 0; e < u->count; e++) {
         uint64_t lo, hi;

         if (!g2_track_use_range(ds, u, e, &lo, &hi)) {
            a->all = true;
            w->all |= u->write;
            continue;
         }
         g2_ranges_add(a, lo, hi);
         if (u->write)
            g2_ranges_add(w, lo, hi);
      }
   }
}

/* Whether a shader run by (or copied for by) the vertex/tiler subqueue overlaps: reads against
 * w, writes against a. Returns 0, or 1 for a read, 2 for a write, 3 for something unknown. */
static inline unsigned
g2_track_shader_hits(struct panvk_device *dev, struct g2_ranges *w, const struct g2_ranges *a,
                     const struct panvk_descriptor_state *ds,
                     const struct panvk_g2_mem_info *m, bool reads_only, bool global_bufs)
{
   const bool any_w = !g2_ranges_empty(w), any_a = !g2_ranges_empty(a);

   if (!any_w && (reads_only || !any_a))
      return 0;
   if (!m->valid || (m->unknown_r && any_w) || (m->unknown_w && !reads_only && any_a))
      return 3;
   if (m->global_r && any_w && (!global_bufs || g2_ranges_hit_bufs(dev, w, 1)))
      return 3;
   for (uint32_t k = 0; k < m->count; k++) {
      const struct panvk_g2_mem_use *u = &m->use[k];
      const bool write = u->write && !reads_only;

      for (uint32_t e = 0; e < u->count; e++) {
         uint64_t lo, hi;

         if (!g2_track_use_range(ds, u, e, &lo, &hi))
            return 3;
         if (g2_ranges_hit(w, lo, hi))
            return write ? 2 : 1;
         if (write && g2_ranges_hit(a, lo, hi))
            return 2;
      }
   }
   return 0;
}

/* The view behind texture k of a vertex shader, NULL when not known. Holds g2_views.lock. */
static inline const struct panvk_image_view *
g2_track_view(struct panvk_device *dev, const struct panvk_descriptor_state *ds,
              const struct panvk_g2_mem_info *m, uint32_t k)
{
   const struct panvk_descriptor_set *set =
      m->img[k].set < MAX_SETS ? ds->sets[m->img[k].set] : NULL;

   if (!set || !set->descs.host || m->img[k].index >= set->desc_count)
      return NULL;

   struct mali_texture_packed packed;
   memcpy(&packed, (const uint8_t *)set->descs.host +
                      (size_t)m->img[k].index * PANVK_DESCRIPTOR_SIZE, sizeof(packed));
   pan_unpack(&packed, TEXTURE, desc);
   if (desc.type != MALI_DESCRIPTOR_TYPE_TEXTURE)
      return NULL;
   return _mesa_hash_table_u64_search(dev->g2_views.ht, desc.surfaces);
}

/* Whether a texture of a vertex shader lies in w. Anything not known counts as a hit. */
static inline bool
g2_track_image_hits(struct panvk_device *dev, const struct g2_ranges *w,
                    const struct panvk_descriptor_state *ds, const struct panvk_g2_mem_info *m)
{
   if (g2_ranges_empty(w))
      return false;
   if (!m->valid || m->img_unknown || !dev->g2_views.ht)
      return true;

   bool hit = false;
   simple_mtx_lock(&dev->g2_views.lock);
   for (uint32_t k = 0; k < m->img_count && !hit; k++) {
      const struct panvk_image_view *view = g2_track_view(dev, ds, m, k);

      hit = !view || g2_ranges_hit(w, view->g2_mem.lo, view->g2_mem.hi);
   }
   simple_mtx_unlock(&dev->g2_views.lock);
   return hit;
}

/* Which of the two range sets a texture of a shader lies in, bit 0 and bit 1; both when not known. */
static inline uint8_t
g2_track_image_hits2(struct panvk_device *dev, const struct g2_ranges w[2],
                     const struct panvk_descriptor_state *ds, const struct panvk_g2_mem_info *m)
{
   const uint8_t want = (g2_ranges_empty(&w[0]) ? 0 : 1) | (g2_ranges_empty(&w[1]) ? 0 : 2);

   if (!want || (m->valid && !m->img_unknown && !m->img_count))
      return 0;
   if (!m->valid || m->img_unknown || !dev->g2_views.ht)
      return want;

   uint8_t hit = 0;
   simple_mtx_lock(&dev->g2_views.lock);
   for (uint32_t k = 0; k < m->img_count && hit != want; k++) {
      const struct panvk_image_view *view = g2_track_view(dev, ds, m, k);

      for (unsigned i = 0; i < 2; i++) {
         if ((want & BITFIELD_BIT(i)) &&
             (!view || g2_ranges_hit(&w[i], view->g2_mem.lo, view->g2_mem.hi)))
            hit |= BITFIELD_BIT(i);
      }
   }
   simple_mtx_unlock(&dev->g2_views.lock);
   return hit;
}

/* Bit 6: what the vertex shader of a draw touches although the vertex/tiler subqueue has not
 * waited for everything before this command buffer yet. Buffers it reads are not listed. */
static inline void
g2_track_early(struct panvk_device *dev, struct g2_track *t,
               const struct panvk_descriptor_state *ds, const struct panvk_g2_mem_info *m,
               bool reads_images)
{
   if (!m->valid || m->unknown_r) {
      t->early_all |= G2_EARLY_SHADER;
      return;
   }
   t->early_w |= m->unknown_w;
   for (uint32_t k = 0; k < m->count && !t->early_w; k++)
      t->early_w = m->use[k].write;
   if (!reads_images || t->early_img.all)
      return;
   if (m->img_unknown || !dev->g2_views.ht) {
      t->early_img.all = true;
      return;
   }

   simple_mtx_lock(&dev->g2_views.lock);
   for (uint32_t k = 0; k < m->img_count; k++) {
      const struct panvk_image_view *view = g2_track_view(dev, ds, m, k);

      if (view)
         g2_ranges_add(&t->early_img, view->g2_mem.lo, view->g2_mem.hi);
      else
         t->early_img.all = true;
   }
   simple_mtx_unlock(&dev->g2_views.lock);
}

/* The vertex/tiler subqueue waited for everything the barriers so far ask of it. */
static inline void
g2_track_settle(struct g2_track *t)
{
   t->pend = 0;
   for (uint32_t x = 0; x < PANVK_SUBQUEUE_COUNT; x++) {
      g2_ranges_clear(&t->w[x][0]);
      g2_ranges_clear(&t->a[x][0]);
   }
}

/* A barrier makes the vertex/tiler subqueue wait for the subqueues in mask. One that is not
 * among them may still come before it through one that is: its work so far counts as well, but
 * stays listed as work no wait of the vertex/tiler subqueue itself has covered. */
static inline void
g2_track_barrier(struct g2_track *t, uint32_t mask)
{
   if (!mask)
      return;
   t->pend |= mask;
   for (uint32_t x = 0; x < PANVK_SUBQUEUE_COUNT; x++) {
      /* Slot 0 holds what render passes write (g2_track_attachment()). */
      const bool direct = mask & BITFIELD_BIT(x ? x : PANVK_SUBQUEUE_FRAGMENT);

      g2_ranges_merge(&t->w[x][0], &t->w[x][1]);
      g2_ranges_merge(&t->a[x][0], &t->a[x][1]);
      if (direct) {
         g2_ranges_clear(&t->w[x][1]);
         g2_ranges_clear(&t->a[x][1]);
      }
   }
}

/* Memory of an image a render pass writes: a buffer may alias it. */
static inline void
g2_track_attachment(struct g2_track *t, const struct vk_image *vk)
{
   const struct panvk_image *img = container_of(vk, struct panvk_image, vk);
   struct g2_ranges *w = &t->w[PANVK_SUBQUEUE_VERTEX_TILER][1];

   for (uint32_t p = 0; p < img->plane_count; p++) {
      const struct pan_image_layout *layout = &img->planes[p].plane.layout;
      const uint64_t base = img->planes[p].plane.base;
      const uint64_t end = base + layout->slices[0].offset_B + layout->data_size_B;

      if (!base || img->sparse.device_address) {
         w->all = t->cw[1].all = t->ca[1].all = true;
      } else {
         g2_ranges_add(w, base, end);
         g2_ranges_add(&t->cw[1], base, end);
         g2_ranges_add(&t->ca[1], base, end);
      }
   }
}

static inline void
g2_track_unknown(struct g2_track *t, unsigned x)
{
   t->w[x][1].all = t->a[x][1].all = true;
   if (x == PANVK_SUBQUEUE_FRAGMENT)
      t->cw[1].all = t->ca[1].all = true;
}

/* Bit 11: the compute subqueue defers a wait on the fragment subqueue up to where that stands now,
 * so all fragment work so far counts. */
static inline void
g2_track_cf_defer(struct g2_track *t)
{
   g2_ranges_merge(&t->cw[0], &t->cw[1]);
   g2_ranges_merge(&t->ca[0], &t->ca[1]);
   g2_ranges_merge(&t->cv[0], &t->cv[1]);
   g2_ranges_clear(&t->cw[1]);
   g2_ranges_clear(&t->ca[1]);
   g2_ranges_clear(&t->cv[1]);
}

/* Bit 11: the compute subqueue waits for the fragment work in [0]. */
static inline void
g2_track_cf_waited(struct g2_track *t)
{
   g2_ranges_clear(&t->cw[0]);
   g2_ranges_clear(&t->ca[0]);
   g2_ranges_clear(&t->cv[0]);
}

/* Bit 11: whether a copy that writes [w0, w1) and reads [r0, r1) can go ahead of the fragment
 * work the compute subqueue has not waited for. */
static inline bool
g2_track_cf_clear(const struct g2_track *t, const uint64_t *w, const uint64_t *r)
{
   return !g2_ranges_hit(&t->ca[0], w[0], w[1]) && !g2_ranges_hit(&t->cv[0], w[0], w[1]) &&
          !g2_ranges_hit(&t->cw[0], r[0], r[1]);
}

/* PANVK_G2_IDVS_EARLY=2: starts from what the command buffers so far have found. */
static inline void
g2_track_hot_begin(struct panvk_device *dev, struct g2_track *t, bool fresh)
{
   STATIC_ASSERT(ARRAY_SIZE(dev->g2_hot.r) == G2_TRACK_RANGES &&
                 sizeof(dev->g2_hot.r) == sizeof(t->hot.r));
   simple_mtx_lock(&dev->g2_hot.lock);
   /* Buffers come and go, and what an application does changes. What still matters is back after
    * one wait per buffer. */
   if (fresh && ++dev->g2_hot.begun % 8192 == 0) {
      dev->g2_hot.unknown = false;
      dev->g2_hot.count = 0;
   }
   t->hot_unknown = dev->g2_hot.unknown;
   t->hot.count = dev->g2_hot.count;
   memcpy(t->hot.r, dev->g2_hot.r, t->hot.count * sizeof(t->hot.r[0]));
   simple_mtx_unlock(&dev->g2_hot.lock);
}

/* PANVK_G2_IDVS_EARLY=2: a copy to [lo, hi) had to wait for nothing but draws whose varyings are
 * not shaded yet. From now on draws that read the buffer it lies in shade them early: Eden rewrites
 * hundreds of places in a few buffers. */
static inline void
g2_track_hot_add(struct panvk_device *dev, struct g2_track *t, uint64_t lo, uint64_t hi)
{
   panvk_g2_bufs_around(&dev->g2_bufs[0], &lo, &hi);
   simple_mtx_lock(&dev->g2_hot.lock);
   if (t->cv[0].all) {
      dev->g2_hot.unknown = true;
   } else {
      struct g2_ranges r = {.count = dev->g2_hot.count};

      memcpy(r.r, dev->g2_hot.r, r.count * sizeof(r.r[0]));
      g2_ranges_add(&r, lo, hi);
      dev->g2_hot.count = r.count;
      memcpy(dev->g2_hot.r, r.r, r.count * sizeof(r.r[0]));
   }
   simple_mtx_unlock(&dev->g2_hot.lock);
   g2_track_hot_begin(dev, t, false);
}

/* Bit 11: the vertex/tiler subqueue waits for the subqueues in mask only; what it still defers
 * stays listed. Slot 0 (render pass writes) goes with the fragment subqueue. */
static inline void
g2_track_settle_some(struct g2_track *t, uint32_t mask)
{
   t->pend &= ~mask;
   for (uint32_t x = 0; x < PANVK_SUBQUEUE_COUNT; x++) {
      if (!(mask & BITFIELD_BIT(x ? x : PANVK_SUBQUEUE_FRAGMENT)))
         continue;
      g2_ranges_clear(&t->w[x][0]);
      g2_ranges_clear(&t->a[x][0]);
   }
}

#endif
#endif
