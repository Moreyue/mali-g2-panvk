/*
 * Copyright © 2021 Collabora Ltd.
 * SPDX-License-Identifier: MIT
 */

#ifndef PANVK_BUFFER_H
#define PANVK_BUFFER_H

#include <stdint.h>

#include "util/rb_tree.h"
#include "vk_buffer.h"

struct panvk_priv_bo;

struct panvk_device;
struct panvk_image;

/* A bound image (or plane of a disjoint one) or buffer in panvk_device::g2_alias. crc: the image,
 * if it may have CRCs. */
struct panvk_g2_alias_entry {
   struct uinterval_node node;
   uint64_t lo, hi;
   struct panvk_image *crc;
   bool listed;
};
void panvk_g2_alias_add(struct panvk_device *dev, struct panvk_g2_alias_entry *e,
                        struct panvk_image *image, uint64_t lo, uint64_t size);
void panvk_g2_alias_remove(struct panvk_device *dev, struct panvk_g2_alias_entry *e);

struct panvk_buffer {
   struct vk_buffer vk;
   struct panvk_g2_alias_entry g2_alias;
   /* Which lists of panvk_device::g2_bufs hold it. */
   uint32_t g2_listed;
};

VK_DEFINE_NONDISP_HANDLE_CASTS(panvk_buffer, vk.base, VkBuffer,
                               VK_OBJECT_TYPE_BUFFER)

static inline uint64_t
panvk_buffer_gpu_ptr(const struct panvk_buffer *buffer, uint64_t offset)
{
   if (!buffer->vk.device_address)
      return 0;

   return vk_buffer_address(&buffer->vk, offset);
}

static inline uint64_t
panvk_buffer_range(const struct panvk_buffer *buffer, uint64_t offset,
                   uint64_t range)
{
   if (!buffer->vk.device_address)
      return 0;

   return vk_buffer_range(&buffer->vk, offset, range);
}

struct panvk_g2_buf_list;
void panvk_g2_bufs_init(struct panvk_g2_buf_list *l);
void panvk_g2_bufs_finish(struct panvk_g2_buf_list *l);
/* Whether a listed buffer overlaps the range; the caller holds the lock. */
bool panvk_g2_bufs_hit(const struct panvk_g2_buf_list *l, uint64_t lo, uint64_t hi);

#endif
