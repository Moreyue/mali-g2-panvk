/*
 * Copyright © 2021 Collabora Ltd.
 * SPDX-License-Identifier: MIT
 */

#ifndef PANVK_IMAGE_VIEW_H
#define PANVK_IMAGE_VIEW_H

#ifndef PAN_ARCH
#error "PAN_ARCH must be defined"
#endif

#include <stdint.h>

#include "vk_image.h"

#include "pan_texture.h"

#include "genxml/gen_macros.h"
#include "panvk_image.h"

struct panvk_priv_bo;

struct panvk_image_view {
   struct vk_image_view vk;

   struct pan_image_view pview;

   struct panvk_priv_mem mem;

   /* PANVK_G2_VT_TRACK: the memory of the image, on the device's list under the address of the
    * planes in each texture descriptor. Empty: not listed. */
   struct {
      uint64_t lo, hi;
      uint64_t key[PANVK_MAX_PLANES];
      /* and of the first storage descriptor */
      uint64_t sto_key;
   } g2_mem;

   struct {
      union {
         struct mali_texture_packed tex[PANVK_MAX_PLANES];
         struct {
            struct mali_texture_packed tex;
            struct mali_texture_packed other_aspect_tex;
         } zs;
      };
#if PAN_ARCH >= 9
      /* Valhall passes a limited texture descriptor to the LEA_TEX instruction */
      struct mali_texture_packed storage_tex[PANVK_MAX_PLANES];
#else
      struct mali_attribute_buffer_packed img_attrib_buf[2];
#endif
   } descs;

   /* PANVK_G2_AFBC_STORAGE: the image may lose its compression (panvk_image::g2_plain). tex: the
    * descriptor to sample it then, which descs.storage_tex goes with. Both are made when the first
    * of them is needed, which sets ready, from pview, with size bytes each at offset in mem.
    * lo, hi: the memory, like g2_mem, under g2_mem.key[1]. */
   bool has_g2_plain;
   struct {
      uint32_t ready;
      uint32_t offset, size;
      uint64_t lo, hi;
      struct pan_image_view pview;
      struct mali_texture_packed tex;
   } g2_plain;

   /* One image each for 2x 4x 8x 16x. We don't support more than 16x. */
   VkImageView ms_views[4];
};

VK_DEFINE_NONDISP_HANDLE_CASTS(panvk_image_view, vk.base, VkImageView,
                               VK_OBJECT_TYPE_IMAGE_VIEW);

#if PAN_ARCH == 15
struct panvk_device;
void panvk_per_arch(g2_plain_view_init)(struct panvk_device *dev, struct panvk_image_view *view);
#endif

static inline uint32_t
panvk_image_view_plane_index(struct panvk_image_view *view)
{
   struct panvk_image *image =
      container_of(view->vk.image, struct panvk_image, vk);

   if (vk_format_is_depth_or_stencil(view->vk.image->format) &&
       view->vk.aspects == VK_IMAGE_ASPECT_COLOR_BIT) {
      /* Color views of ZS is needed for meta copies. 1 byte format is always
       * stencil, and if it's not the stencil component the caller wants, it
       * has to be the depth.
       */
      if (vk_format_get_blocksize(view->vk.view_format) == 1)
         return panvk_plane_index(image, VK_IMAGE_ASPECT_STENCIL_BIT);
      else
         return panvk_plane_index(image, VK_IMAGE_ASPECT_DEPTH_BIT);
   } else {
      return panvk_plane_index(image, view->vk.aspects);
   }
}

static_assert(offsetof(struct panvk_image_view, descs.zs.tex) ==
                       offsetof(struct panvk_image_view, descs.tex),
              "ZS texture descriptor must alias with color texture descriptor");

#endif
