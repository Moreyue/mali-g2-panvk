/*
 * Copyright 2026 mali-g2-project
 * SPDX-License-Identifier: MIT
 *
 * The frame halfway between two frames, drawn with ordinary Vulkan commands: brightness pyramids,
 * a block motion search over them, and a pass that blends the two frames along the vectors.
 * Also built into tools/vulkan_interp.c, which brings its own dispatch table.
 */

#ifndef PANVK_G2_INTERP_H
#define PANVK_G2_INTERP_H

#include <stdbool.h>
#include <stdint.h>

#ifdef PANVK_G2_INTERP_STANDALONE
#include "vulkan_interp_table.h"
#else
#include "vk_dispatch_table.h"
#endif

#define G2_INTERP_SLOTS 4
/* The pyramids, the motion search, its smoothing, the blending. */
#define G2_INTERP_PARTS 4

struct g2_interp;

struct g2_interp_info {
   VkDevice device;
   const struct vk_device_dispatch_table *table;
   const VkPhysicalDeviceMemoryProperties *memory; /* only read while creating */
   double tick_ms;                                 /* milliseconds per timestamp tick */
   VkExtent2D extent;
   VkFormat format;
   bool srgb;         /* the frames' views decode sRGB */
   bool show_vectors; /* draw the motion vectors as colours instead of the frame */
};

struct g2_interp_stats {
   float gpu_ms;     /* 0 without timestamps */
   float part_ms[G2_INTERP_PARTS];
   float difference; /* mean brightness difference left along the vectors, 0..1 */
   float moving;     /* share of blocks that move */
   bool cut;         /* nothing in common: the new frame was shown instead */
};

struct g2_interp *panvk_g2_interp_create(const struct g2_interp_info *info);
void panvk_g2_interp_destroy(struct g2_interp *in);

/* Both frames must be readable in SHADER_READ_ONLY_OPTIMAL and out be in
 * COLOR_ATTACHMENT_OPTIMAL. The numbers name the frames: consecutive ones let the previous
 * frame's pyramid be used again. The slot's last use must have finished on the GPU. */
void panvk_g2_interp_record(struct g2_interp *in, VkCommandBuffer cmd, unsigned slot,
                            VkImageView previous, uint64_t previous_number, VkImageView current,
                            uint64_t current_number, VkImageView out);

/* What the slot's last use measured, once it has finished on the GPU. */
bool panvk_g2_interp_stats(struct g2_interp *in, unsigned slot, struct g2_interp_stats *stats);

#endif
