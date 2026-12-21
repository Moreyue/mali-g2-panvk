/*
 * Copyright 2026 mali-g2-project
 * SPDX-License-Identifier: MIT
 *
 * Frame generation's LSFG mode: the frame between two frames made by Lossless Scaling's shaders, read from the user's
 * own Lossless.dll (lsfg/, GPL-3.0-or-later, built with -Dpanvk-g2-lsfg=true). Same use as panvk_g2_interp.h.
 *
 * The DLL: PANVK_G2_LSFG_DLL, else Lossless.dll in PANVK_SHARED_DIR (/storage/emulated/0/panvk, for applications with
 * all files access), else in the application's folder on the shared storage
 * (/storage/emulated/0/Android/data/<package>/files), else next to the driver. PANVK_G2_LSFG_FLOW (25..100, default 50):
 * the resolution of the motion search in percent of the frame's. R8G8B8A8_UNORM frames are read where they are, others
 * are copied into the chain first; PANVK_G2_LSFG_COPY=1 copies them always.
 */

#ifndef PANVK_G2_LSFG_H
#define PANVK_G2_LSFG_H

#include <stdbool.h>
#include <stdint.h>

#include "panvk_g2_interp.h"

struct g2_lsfg;

struct g2_lsfg_info {
   VkDevice device;
   VkQueue queue; /* for the one submission that puts the images in their layout, waited for */
   uint32_t queue_family;
   const struct vk_device_dispatch_table *table;
   const VkPhysicalDeviceMemoryProperties *memory;
   VkDeviceSize uniform_align;
   double tick_ms;
   VkExtent2D extent;
   VkFormat format;
   const VkImage *images; /* the swapchain's */
   uint32_t image_count;
};

/* Whether frames of the format can go into the chain as they are (8 bits per channel, 4 channels). */
bool panvk_g2_lsfg_format_ok(VkFormat format);
/* NULL, logged, without a DLL or when the chain cannot be made. One at a time in a process. */
struct g2_lsfg *panvk_g2_lsfg_create(const struct g2_lsfg_info *info);
void panvk_g2_lsfg_destroy(struct g2_lsfg *lsfg);

/* previous and current are swapchain images (indices), in PRESENT_SRC_KHR and left so; out comes in UNDEFINED and is
 * left in PRESENT_SRC_KHR. The numbers name the frames: a frame the chain has not seen before current is put in first.
 * The slot's last use must have finished on the GPU. */
void panvk_g2_lsfg_record(struct g2_lsfg *lsfg, VkCommandBuffer cmd, unsigned slot, uint32_t previous,
                          uint64_t previous_number, uint32_t current, uint64_t current_number, VkImage out);

/* What the slot's last use measured (gpu_ms; part_ms: the copy in, the frame's own passes, the generation, the copy
 * out), once it has finished on the GPU. */
bool panvk_g2_lsfg_stats(struct g2_lsfg *lsfg, unsigned slot, struct g2_interp_stats *stats);

#endif
