/*
 * Copyright 2026 mali-g2-project
 * SPDX-License-Identifier: MIT
 *
 * Built only with lsfg/ (GPL-3.0-or-later), and a driver built with it is a combined work under GPL-3.0-or-later.
 */

#include "panvk_g2_lsfg.h"
#include "panvk_physical_device.h"

#include "lsfg/lsfg_host.h"
#include "lsfg/lsfg.h"

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "util/log.h"
#include "util/macros.h"
#include "util/os_time.h"
#include "util/u_debug.h"

DEBUG_GET_ONCE_OPTION(g2_lsfg_dll, "PANVK_G2_LSFG_DLL", NULL)
DEBUG_GET_ONCE_NUM_OPTION(g2_lsfg_flow, "PANVK_G2_LSFG_FLOW", 50)
DEBUG_GET_ONCE_NUM_OPTION(g2_lsfg_copy, "PANVK_G2_LSFG_COPY", 0)

lsfg_vk_table lsfg_vk_fns;
lsfg_v lsfg_v_dev = {.qmu = PTHREAD_MUTEX_INITIALIZER};

/* Start, after the copy in, after the frame's passes, after the generation, after the copy out. */
#define QUERIES 5

struct g2_lsfg {
   struct g2_lsfg_info info;
   const struct vk_device_dispatch_table *t;
   lsfg_chain *chain;
   VkImage out_image;
   VkImageView out_view;
   VkDeviceMemory out_memory;
   VkQueryPool queries;
   VkImage images[LSFG_MAX_VIEWS];
   VkImageView views[LSFG_MAX_VIEWS]; /* frames read where they are */
   bool in_place;
   bool used[G2_INTERP_SLOTS];
   bool fed_any;
   uint64_t fed;
};

static struct g2_lsfg *owner;
static const struct vk_device_dispatch_table *proc_table;
static lsfg_modules modules;
static int modules_state; /* 1 loaded, -1 failed */

static PFN_vkVoidFunction VKAPI_CALL
lsfg_proc(VkDevice device, const char *name)
{
   return vk_device_dispatch_table_get(proc_table, name);
}

static void
fill_table(const struct vk_device_dispatch_table *t)
{
#define SET(f) vk.vk##f = t->f;
   SET(AllocateCommandBuffers) SET(AllocateDescriptorSets) SET(AllocateMemory) SET(BeginCommandBuffer)
   SET(BindBufferMemory) SET(BindImageMemory) SET(CmdBindDescriptorSets) SET(CmdBindPipeline) SET(CmdDispatch)
   SET(CmdPipelineBarrier) SET(CreateBuffer) SET(CreateCommandPool) SET(CreateComputePipelines)
   SET(CreateDescriptorPool) SET(CreateDescriptorSetLayout) SET(CreateImage) SET(CreateImageView)
   SET(CreatePipelineLayout) SET(CreateSampler) SET(CreateShaderModule) SET(DestroyBuffer) SET(DestroyImage)
   SET(DestroyImageView) SET(DestroySampler) SET(DestroyShaderModule) SET(EndCommandBuffer) SET(FreeMemory)
   SET(GetBufferMemoryRequirements) SET(GetImageMemoryRequirements) SET(MapMemory) SET(QueueSubmit)
   SET(QueueWaitIdle) SET(UpdateDescriptorSets) SET(CmdClearColorImage)
#undef SET
   proc_table = t;
   vk.vkGetDeviceProcAddr = lsfg_proc;
}

static bool
find_dll(char *path, size_t size)
{
   const char *knob = debug_get_option_g2_lsfg_dll();
   if (knob && *knob) {
      snprintf(path, size, "%s", knob);
      return !access(path, R_OK);
   }
   snprintf(path, size, PANVK_SHARED_DIR "/Lossless.dll");
   if (!access(path, R_OK))
      return true;
   if (panvk_app_files(path, size - 16)) {
      strcat(path, "/Lossless.dll");
      if (!access(path, R_OK))
         return true;
   }
   Dl_info dl;
   if (dladdr((void *)find_dll, &dl) && dl.dli_fname &&
       snprintf(path, size, "%s", dl.dli_fname) < (int)size - 16) {
      char *slash = strrchr(path, '/');
      if (slash) {
         strcpy(slash + 1, "Lossless.dll");
         if (!access(path, R_OK))
            return true;
      }
   }
   return false;
}

static bool
load_modules(void)
{
   if (modules_state)
      return modules_state > 0;
   modules_state = -1;
   char path[320];
   if (!find_dll(path, sizeof(path))) {
      mesa_logw("panvk lsfg: no Lossless.dll (PANVK_G2_LSFG_DLL, " PANVK_SHARED_DIR
                ", the application's folder or next to the driver)");
      return false;
   }
   const int r = lsfg_dll_load(path, &modules);
   if (r != LSFG_OK) {
      mesa_logw("panvk lsfg: %s: %s", path, lsfg_status_name(r));
      return false;
   }
   mesa_logi("panvk lsfg: %d shaders from %s", modules.n, path);
   modules_state = 1;
   return true;
}

bool
panvk_g2_lsfg_format_ok(VkFormat format)
{
   switch (format) {
   case VK_FORMAT_R8G8B8A8_UNORM:
   case VK_FORMAT_R8G8B8A8_SRGB:
   case VK_FORMAT_B8G8R8A8_UNORM:
   case VK_FORMAT_B8G8R8A8_SRGB:
      return true;
   default:
      return false;
   }
}

static bool
make_output(struct g2_lsfg *l)
{
   const struct vk_device_dispatch_table *t = l->t;
   const VkDevice device = l->info.device;
   const VkImageCreateInfo image = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
      .imageType = VK_IMAGE_TYPE_2D,
      .format = VK_FORMAT_R8G8B8A8_UNORM,
      .extent = {l->info.extent.width, l->info.extent.height, 1},
      .mipLevels = 1,
      .arrayLayers = 1,
      .samples = VK_SAMPLE_COUNT_1_BIT,
      .tiling = VK_IMAGE_TILING_OPTIMAL,
      .usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
   };
   if (t->CreateImage(device, &image, NULL, &l->out_image) != VK_SUCCESS)
      return false;
   VkMemoryRequirements req;
   t->GetImageMemoryRequirements(device, l->out_image, &req);
   const VkMemoryAllocateInfo alloc = {
      .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
      .allocationSize = req.size,
      .memoryTypeIndex = vka_mem_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0),
   };
   if (alloc.memoryTypeIndex == UINT32_MAX ||
       t->AllocateMemory(device, &alloc, NULL, &l->out_memory) != VK_SUCCESS ||
       t->BindImageMemory(device, l->out_image, l->out_memory, 0) != VK_SUCCESS)
      return false;
   const VkImageViewCreateInfo view = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
      .image = l->out_image,
      .viewType = VK_IMAGE_VIEW_TYPE_2D,
      .format = VK_FORMAT_R8G8B8A8_UNORM,
      .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
   };
   return t->CreateImageView(device, &view, NULL, &l->out_view) == VK_SUCCESS;
}

struct g2_lsfg *
panvk_g2_lsfg_create(const struct g2_lsfg_info *info)
{
   if (owner) {
      mesa_logw("panvk lsfg: one chain at a time");
      return NULL;
   }
   if (!load_modules())
      return NULL;

   struct g2_lsfg *l = calloc(1, sizeof(*l));
   if (!l)
      return NULL;
   l->info = *info;
   l->t = info->table;
   fill_table(info->table);
   V.dev = info->device;
   V.q = info->queue;
   V.qf = info->queue_family;
   V.ub_align = info->uniform_align;
   V.null_desc = false; /* the application's device may not have them on */
   V.mem = *info->memory;

   const VkQueryPoolCreateInfo queries = {
      .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
      .queryType = VK_QUERY_TYPE_TIMESTAMP,
      .queryCount = QUERIES * G2_INTERP_SLOTS,
   };
   if (info->image_count > LSFG_MAX_VIEWS) {
      mesa_logw("panvk lsfg: %u swapchain images, at most %d", info->image_count, LSFG_MAX_VIEWS);
      free(l);
      return NULL;
   }
   memcpy(l->images, info->images, info->image_count * sizeof(VkImage));
   if (l->t->CreateQueryPool(info->device, &queries, NULL, &l->queries) != VK_SUCCESS ||
       !make_output(l)) {
      mesa_logw("panvk lsfg: no output image");
      panvk_g2_lsfg_destroy(l);
      return NULL;
   }

   const int flow = CLAMP(debug_get_option_g2_lsfg_flow(), 25, 100);
   VkImage outs[LSFG_MAX_GENERATIONS];
   VkImageView views[LSFG_MAX_GENERATIONS];
   for (unsigned i = 0; i < LSFG_MAX_GENERATIONS; i++) {
      outs[i] = l->out_image;
      views[i] = l->out_view;
   }
   const int64_t t0 = os_time_get_nano();
   l->chain = lsfg_chain_new(&modules, info->extent, flow / 100.0f, outs, views);
   if (!l->chain) {
      mesa_logw("panvk lsfg: the chain for %ux%u could not be made", info->extent.width,
                info->extent.height);
      panvk_g2_lsfg_destroy(l);
      return NULL;
   }
   l->in_place = info->format == VK_FORMAT_R8G8B8A8_UNORM && !debug_get_option_g2_lsfg_copy();
   for (uint32_t i = 0; l->in_place && i < info->image_count; i++) {
      const VkImageViewCreateInfo view = {
         .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
         .image = l->images[i],
         .viewType = VK_IMAGE_VIEW_TYPE_2D,
         .format = info->format,
         .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
      };
      l->in_place = l->t->CreateImageView(info->device, &view, NULL, &l->views[i]) == VK_SUCCESS;
   }
   l->in_place = l->in_place && lsfg_chain_frames(l->chain, l->views, info->image_count,
                                                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
   mesa_logi("panvk lsfg: chain for %ux%u, motion search at %d%%, frames %s, made in %.1f ms",
             info->extent.width, info->extent.height, flow, l->in_place ? "read in place" : "copied in",
             (os_time_get_nano() - t0) / 1e6);
   owner = l;
   return l;
}

void
panvk_g2_lsfg_destroy(struct g2_lsfg *l)
{
   if (!l)
      return;
   const struct vk_device_dispatch_table *t = l->t;
   const VkDevice device = l->info.device;
   lsfg_chain_free(l->chain);
   for (unsigned i = 0; i < LSFG_MAX_VIEWS; i++)
      t->DestroyImageView(device, l->views[i], NULL);
   t->DestroyImageView(device, l->out_view, NULL);
   t->DestroyImage(device, l->out_image, NULL);
   t->FreeMemory(device, l->out_memory, NULL);
   t->DestroyQueryPool(device, l->queries, NULL);
   if (owner == l)
      owner = NULL;
   free(l);
}

static void
memory_barrier(struct g2_lsfg *l, VkCommandBuffer cmd, VkPipelineStageFlags2 from,
               VkAccessFlags2 from_access, VkPipelineStageFlags2 to, VkAccessFlags2 to_access)
{
   const VkMemoryBarrier2 barrier = {
      .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
      .srcStageMask = from,
      .srcAccessMask = from_access,
      .dstStageMask = to,
      .dstAccessMask = to_access,
   };
   const VkDependencyInfo dep = {
      .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
      .memoryBarrierCount = 1,
      .pMemoryBarriers = &barrier,
   };
   l->t->CmdPipelineBarrier2(cmd, &dep);
}

static void
image_barrier(struct g2_lsfg *l, VkCommandBuffer cmd, VkImage image, VkImageLayout from,
              VkImageLayout to)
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
   l->t->CmdPipelineBarrier2(cmd, &dep);
}

static void
copy(struct g2_lsfg *l, VkCommandBuffer cmd, VkImage from, VkImageLayout from_layout, VkImage to,
     VkImageLayout to_layout)
{
   const VkImageCopy region = {
      .srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
      .dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
      .extent = {l->info.extent.width, l->info.extent.height, 1},
   };
   l->t->CmdCopyImage(cmd, from, from_layout, to, to_layout, 1, &region);
}

/* The frame into the chain's input for its number, which the chain's passes read in GENERAL. */
static void
copy_in(struct g2_lsfg *l, VkCommandBuffer cmd, VkImage frame, uint64_t number)
{
   memory_barrier(l, cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                  VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT,
                  VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
   image_barrier(l, cmd, frame, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
   copy(l, cmd, frame, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, lsfg_chain_input(l->chain, number),
        VK_IMAGE_LAYOUT_GENERAL);
   image_barrier(l, cmd, frame, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
}

static void
timestamp(struct g2_lsfg *l, VkCommandBuffer cmd, unsigned slot, unsigned i)
{
   l->t->CmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, l->queries,
                            QUERIES * slot + i);
}

void
panvk_g2_lsfg_record(struct g2_lsfg *l, VkCommandBuffer cmd, unsigned slot, uint32_t previous,
                     uint64_t previous_number, uint32_t current, uint64_t current_number, VkImage out)
{
   /* The passes of a frame use the two before it: a frame the chain missed goes in first. */
   const bool missed = !l->fed_any || l->fed != previous_number;
   l->t->CmdResetQueryPool(cmd, l->queries, QUERIES * slot, QUERIES);
   timestamp(l, cmd, slot, 0);
   if (l->in_place) {
      image_barrier(l, cmd, l->images[previous], VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      image_barrier(l, cmd, l->images[current], VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      if (missed)
         lsfg_chain_shared_at(l->chain, cmd, previous_number, previous);
      timestamp(l, cmd, slot, 1);
      lsfg_chain_shared_at(l->chain, cmd, current_number, current);
      timestamp(l, cmd, slot, 2);
      lsfg_chain_generate_at(l->chain, cmd, current_number, previous, current);
      timestamp(l, cmd, slot, 3);
      image_barrier(l, cmd, l->images[previous], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
      image_barrier(l, cmd, l->images[current], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
   } else {
      if (missed) {
         copy_in(l, cmd, l->images[previous], previous_number);
         lsfg_chain_shared(l->chain, cmd, previous_number);
      }
      copy_in(l, cmd, l->images[current], current_number);
      timestamp(l, cmd, slot, 1);
      lsfg_chain_shared(l->chain, cmd, current_number);
      timestamp(l, cmd, slot, 2);
      lsfg_chain_generate(l->chain, cmd, current_number, 1, 0);
      timestamp(l, cmd, slot, 3);
   }
   memory_barrier(l, cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                  VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
   image_barrier(l, cmd, out, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
   copy(l, cmd, l->out_image, VK_IMAGE_LAYOUT_GENERAL, out, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
   image_barrier(l, cmd, out, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
   timestamp(l, cmd, slot, 4);
   l->fed = current_number;
   l->fed_any = true;
   l->used[slot] = true;
}

bool
panvk_g2_lsfg_stats(struct g2_lsfg *l, unsigned slot, struct g2_interp_stats *stats)
{
   if (!l->used[slot])
      return false;
   *stats = (struct g2_interp_stats){0};
   uint64_t time[QUERIES];
   if (l->t->GetQueryPoolResults(l->info.device, l->queries, QUERIES * slot, QUERIES, sizeof(time),
                                 time, sizeof(time[0]), VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
      stats->gpu_ms = (time[QUERIES - 1] - time[0]) * l->info.tick_ms;
      for (unsigned i = 0; i < G2_INTERP_PARTS; i++)
         stats->part_ms[i] = (time[i + 1] - time[i]) * l->info.tick_ms;
   }
   return true;
}
