/*
 * Copyright 2026 mali-g2-project
 * SPDX-License-Identifier: MIT
 */

#include "panvk_g2_hud.h"

#include <stdlib.h>
#include <string.h>

#include "util/log.h"
#include "util/macros.h"

/* Characters a line holds, lines in the box, and a character's cell in font pixels (5x7 glyphs). */
#define HUD_COLS    24
#define HUD_LINES   4
#define HUD_CELL_W  6
#define HUD_CELL_H  9
#define HUD_BUFFERS 2

/* ' ' to '_', rows top down, bit 4 the leftmost pixel. Lower case is drawn as upper case. */
static const uint8_t hud_font[64][7] = {
   [' ' - 32] = {0},
   ['%' - 32] = {0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03},
   ['(' - 32] = {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02},
   [')' - 32] = {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08},
   ['+' - 32] = {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00},
   [',' - 32] = {0x00, 0x00, 0x00, 0x00, 0x0C, 0x04, 0x08},
   ['-' - 32] = {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00},
   ['.' - 32] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C},
   ['/' - 32] = {0x00, 0x01, 0x02, 0x04, 0x08, 0x10, 0x00},
   ['0' - 32] = {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E},
   ['1' - 32] = {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
   ['2' - 32] = {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F},
   ['3' - 32] = {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E},
   ['4' - 32] = {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02},
   ['5' - 32] = {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},
   ['6' - 32] = {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E},
   ['7' - 32] = {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
   ['8' - 32] = {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E},
   ['9' - 32] = {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C},
   [':' - 32] = {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00},
   ['<' - 32] = {0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02},
   ['=' - 32] = {0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00},
   ['>' - 32] = {0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08},
   ['?' - 32] = {0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04},
   ['A' - 32] = {0x0E, 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11},
   ['B' - 32] = {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E},
   ['C' - 32] = {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E},
   ['D' - 32] = {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C},
   ['E' - 32] = {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F},
   ['F' - 32] = {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10},
   ['G' - 32] = {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F},
   ['H' - 32] = {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11},
   ['I' - 32] = {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E},
   ['J' - 32] = {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C},
   ['K' - 32] = {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11},
   ['L' - 32] = {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F},
   ['M' - 32] = {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11},
   ['N' - 32] = {0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11},
   ['O' - 32] = {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E},
   ['P' - 32] = {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10},
   ['Q' - 32] = {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D},
   ['R' - 32] = {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11},
   ['S' - 32] = {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E},
   ['T' - 32] = {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04},
   ['U' - 32] = {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E},
   ['V' - 32] = {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04},
   ['W' - 32] = {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A},
   ['X' - 32] = {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11},
   ['Y' - 32] = {0x11, 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04},
   ['Z' - 32] = {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F},
};

struct g2_hud {
   VkDevice device;
   const struct vk_device_dispatch_table *t;
   VkFormat format;
   VkOffset2D at;
   VkExtent2D box;
   unsigned scale, cols, lines;
   VkBuffer buffers[HUD_BUFFERS];
   VkDeviceMemory memory;
   uint8_t *map;
   VkDeviceSize stride;
   unsigned current;
};

bool
panvk_g2_hud_format_ok(VkFormat format)
{
   switch (format) {
   case VK_FORMAT_R8G8B8A8_UNORM:
   case VK_FORMAT_R8G8B8A8_SRGB:
   case VK_FORMAT_B8G8R8A8_UNORM:
   case VK_FORMAT_B8G8R8A8_SRGB:
   case VK_FORMAT_A2B10G10R10_UNORM_PACK32:
      return true;
   default:
      return false;
   }
}

static uint32_t
hud_pixel(VkFormat format, uint32_t r, uint32_t g, uint32_t b)
{
   switch (format) {
   case VK_FORMAT_B8G8R8A8_UNORM:
   case VK_FORMAT_B8G8R8A8_SRGB:
      return b | g << 8 | r << 16 | 0xffu << 24;
   case VK_FORMAT_A2B10G10R10_UNORM_PACK32:
      return (r * 1023 / 255) | (g * 1023 / 255) << 10 | (b * 1023 / 255) << 20 | 3u << 30;
   default:
      return r | g << 8 | b << 16 | 0xffu << 24;
   }
}

void
panvk_g2_hud_destroy(struct g2_hud *hud)
{
   if (!hud)
      return;
   for (unsigned i = 0; i < HUD_BUFFERS; i++)
      hud->t->DestroyBuffer(hud->device, hud->buffers[i], NULL);
   hud->t->FreeMemory(hud->device, hud->memory, NULL);
   free(hud);
}

struct g2_hud *
panvk_g2_hud_create(const struct g2_hud_info *info)
{
   if (!panvk_g2_hud_format_ok(info->format))
      return NULL;
   struct g2_hud *hud = calloc(1, sizeof(*hud));
   if (!hud)
      return NULL;
   hud->device = info->device;
   hud->t = info->table;
   hud->format = info->format;

   const unsigned shorter = MIN2(info->extent.width, info->extent.height);
   hud->scale = MAX2(1, shorter * CLAMP(info->size, 1, 4) / 1000);
   /* One line is the frame rate alone: "FPS 120.0 > 240.0" at most. */
   hud->cols = info->lines == 1 ? 17 : HUD_COLS;
   while (hud->cols > 8 && (hud->cols * HUD_CELL_W + 2) * hud->scale > info->extent.width)
      hud->cols--;
   hud->box.width = (hud->cols * HUD_CELL_W + 2) * hud->scale;
   hud->lines = CLAMP(info->lines, 1, HUD_LINES);
   hud->box.height = (hud->lines * HUD_CELL_H + 2) * hud->scale;
   const unsigned margin = 4 * hud->scale;
   if (hud->box.width + 2 * margin > info->extent.width ||
       hud->box.height + 2 * margin > info->extent.height) {
      free(hud);
      return NULL;
   }
   const int position = CLAMP(info->position, 0, 3);
   hud->at.x = position & 1 ? info->extent.width - hud->box.width - margin : margin;
   hud->at.y = position & 2 ? info->extent.height - hud->box.height - margin : margin;

   const VkBufferCreateInfo buffer_info = {
      .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
      .size = (VkDeviceSize)hud->box.width * hud->box.height * 4,
      .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
   };
   for (unsigned i = 0; i < HUD_BUFFERS; i++) {
      if (hud->t->CreateBuffer(hud->device, &buffer_info, NULL, &hud->buffers[i]) != VK_SUCCESS)
         goto fail;
   }
   VkMemoryRequirements req;
   hud->t->GetBufferMemoryRequirements(hud->device, hud->buffers[0], &req);
   hud->stride = ALIGN_POT(req.size, MAX2(req.alignment, 64));
   const VkMemoryPropertyFlags want =
      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
   uint32_t type = UINT32_MAX;
   for (uint32_t i = 0; i < info->memory->memoryTypeCount && type == UINT32_MAX; i++) {
      if ((req.memoryTypeBits & BITFIELD_BIT(i)) &&
          (info->memory->memoryTypes[i].propertyFlags & want) == want)
         type = i;
   }
   if (type == UINT32_MAX)
      goto fail;
   const VkMemoryAllocateInfo alloc = {
      .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
      .allocationSize = hud->stride * HUD_BUFFERS,
      .memoryTypeIndex = type,
   };
   if (hud->t->AllocateMemory(hud->device, &alloc, NULL, &hud->memory) != VK_SUCCESS)
      goto fail;
   for (unsigned i = 0; i < HUD_BUFFERS; i++) {
      if (hud->t->BindBufferMemory(hud->device, hud->buffers[i], hud->memory, i * hud->stride) !=
          VK_SUCCESS)
         goto fail;
   }
   if (hud->t->MapMemory(hud->device, hud->memory, 0, VK_WHOLE_SIZE, 0, (void **)&hud->map) !=
       VK_SUCCESS)
      goto fail;
   panvk_g2_hud_text(hud, "");
   mesa_logi("panvk hud: %ux%u at %d,%d, %u pixels a font pixel", hud->box.width, hud->box.height,
             hud->at.x, hud->at.y, hud->scale);
   return hud;

fail:
   mesa_logw("panvk hud: no buffer for the overlay");
   panvk_g2_hud_destroy(hud);
   return NULL;
}

void
panvk_g2_hud_text(struct g2_hud *hud, const char *text)
{
   const unsigned next = (hud->current + 1) % HUD_BUFFERS;
   uint32_t *px = (uint32_t *)(hud->map + next * hud->stride);
   const unsigned w = hud->box.width, s = hud->scale;
   const uint32_t back = hud_pixel(hud->format, 16, 16, 16);
   const uint32_t first = hud_pixel(hud->format, 255, 224, 64);
   const uint32_t rest = hud_pixel(hud->format, 235, 235, 235);

   for (unsigned i = 0; i < w * hud->box.height; i++)
      px[i] = back;
   unsigned line = 0, col = 0;
   for (const char *c = text; *c && line < hud->lines; c++) {
      if (*c == '\n') {
         line++;
         col = 0;
         continue;
      }
      if (col >= hud->cols)
         continue;
      int ch = *c >= 'a' && *c <= 'z' ? *c - 'a' + 'A' : *c;
      if (ch < 32 || ch > 95)
         ch = '?';
      const uint8_t *glyph = hud_font[ch - 32];
      const uint32_t color = line ? rest : first;
      const unsigned x0 = (1 + col * HUD_CELL_W) * s, y0 = (2 + line * HUD_CELL_H) * s;
      for (unsigned r = 0; r < 7; r++) {
         for (unsigned b = 0; b < 5; b++) {
            if (!(glyph[r] & (0x10 >> b)))
               continue;
            for (unsigned y = 0; y < s; y++) {
               uint32_t *row = px + (y0 + r * s + y) * w + x0 + b * s;
               for (unsigned x = 0; x < s; x++)
                  row[x] = color;
            }
         }
      }
      col++;
   }
   hud->current = next;
}

static void
hud_barrier(const struct vk_device_dispatch_table *t, VkCommandBuffer cmd, VkImage image,
            VkImageLayout from, VkImageLayout to)
{
   const VkImageMemoryBarrier2 barrier = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
      .srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
      .srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT,
      .dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
      .dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT,
      .oldLayout = from,
      .newLayout = to,
      .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .image = image,
      .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
   };
   const VkDependencyInfo dep = {
      .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
      .imageMemoryBarrierCount = 1,
      .pImageMemoryBarriers = &barrier,
   };
   t->CmdPipelineBarrier2(cmd, &dep);
}

void
panvk_g2_hud_record(struct g2_hud *hud, VkCommandBuffer cmd, VkImage image)
{
   const VkBufferImageCopy region = {
      .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
      .imageOffset = {hud->at.x, hud->at.y, 0},
      .imageExtent = {hud->box.width, hud->box.height, 1},
   };
   hud_barrier(hud->t, cmd, image, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
   hud->t->CmdCopyBufferToImage(cmd, hud->buffers[hud->current], image,
                                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
   hud_barrier(hud->t, cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
               VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
}
