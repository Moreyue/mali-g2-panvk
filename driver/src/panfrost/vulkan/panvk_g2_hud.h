/*
 * Copyright 2026 mali-g2-project
 * SPDX-License-Identifier: MIT
 *
 * The performance overlay that frame generation's present hook (panvk_g2_framegen.c) puts on every presented image: a
 * box of text in a corner, drawn on the CPU into a host buffer and copied into the swapchain image. Only the box is
 * touched.
 *
 * PANVK_G2_HUD (debug.mesa.panvk.g2.hud): 0 none, 1 frame rate, 2 also frame times and frame generation.
 * PANVK_G2_HUD_POS: 0 top left, 1 top right, 2 bottom left, 3 bottom right. PANVK_G2_HUD_SIZE: 1..4, default 2.
 */

#ifndef PANVK_G2_HUD_H
#define PANVK_G2_HUD_H

#include <stdbool.h>

#include "vk_dispatch_table.h"
#include "vulkan/vulkan.h"

struct g2_hud;

struct g2_hud_info {
   VkDevice device;
   const struct vk_device_dispatch_table *table;
   const VkPhysicalDeviceMemoryProperties *memory;
   VkExtent2D extent;
   VkFormat format;
   /* lines: of text, 1..4. */
   int position, size, lines;
};

/* The swapchain formats the overlay can write. */
bool panvk_g2_hud_format_ok(VkFormat format);
struct g2_hud *panvk_g2_hud_create(const struct g2_hud_info *info);
/* The GPU must be done with it. */
void panvk_g2_hud_destroy(struct g2_hud *hud);
/* Lines separated by '\n', drawn into the buffer the next copies read. */
void panvk_g2_hud_text(struct g2_hud *hud, const char *text);
/* Copies the box into image, in PRESENT_SRC before and after. */
void panvk_g2_hud_record(struct g2_hud *hud, VkCommandBuffer cmd, VkImage image);

#endif
