/*
 * Copyright 2026 mali-g2-project
 * SPDX-License-Identifier: MIT
 */

#include "panvk_g2_interp.h"

#include <stdlib.h>
#include <string.h>

static const uint32_t luma_spv[] = {
#include "g2_fg_luma_spv.h"
};
static const uint32_t flow_spv[] = {
#include "g2_fg_flow_spv.h"
};
static const uint32_t smooth_spv[] = {
#include "g2_fg_smooth_spv.h"
};
static const uint32_t screen_spv[] = {
#include "g2_fg_screen_spv.h"
};
static const uint32_t blend_spv[] = {
#include "g2_fg_blend_spv.h"
};

/* Level 0 has a quarter of the frame's width and height; a vector covers 4x4 texels of a level. */
#define LEVELS       5
#define FIRST_SHRINK 4
#define BLOCK        4
/* Mean difference along the vectors from which two frames are not the same scene. */
#define CUT_DIFFERENCE 0.07f
/* smooth.comp adds the differences up in these units. */
#define DIFFERENCE_UNIT 4096.0f

/* Timestamps of a slot: one before and one after every part. */
#define QUERIES (G2_INTERP_PARTS + 1)

enum { PASS_LUMA, PASS_FLOW, PASS_SMOOTH, PASS_BLEND, PASS_COUNT };
enum { IMAGE_PYRAMID0, IMAGE_PYRAMID1, IMAGE_FLOW, IMAGE_FINAL, IMAGE_COUNT };

struct luma_params {
   float source_texel[2];
   int32_t size[2];
   int32_t first;
};
struct flow_params {
   float texel[2];
   int32_t grid[2], coarse_grid[2], history_grid[2];
   float pixels;
   int32_t coarsest, finest;
};
struct smooth_params {
   int32_t grid[2];
};
struct blend_params {
   float pixel[2], block[2];
   int32_t grid[2];
   uint32_t cut;
   int32_t show;
};

struct totals {
   uint32_t difference, moving, pad[62];
};

struct g2_interp {
   struct g2_interp_info info;
   const struct vk_device_dispatch_table *t;
   VkSampler sampler;
   VkDescriptorSetLayout set_layout[PASS_COUNT];
   VkPipelineLayout layout[PASS_COUNT];
   VkPipeline pipeline[PASS_COUNT];
   VkImage image[IMAGE_COUNT];
   VkImageView level[IMAGE_COUNT][LEVELS];
   VkDeviceMemory image_memory, totals_memory;
   VkBuffer totals_buffer;
   const struct totals *totals;
   VkQueryPool queries;
   VkExtent2D size[LEVELS], grid[LEVELS];
   bool cleared;
   uint64_t pyramid_of[2]; /* the frame each pyramid was made from, UINT64_MAX for none */
   bool used[G2_INTERP_SLOTS];
};

static int
find_memory(const VkPhysicalDeviceMemoryProperties *memory, uint32_t types,
            VkMemoryPropertyFlags flags)
{
   for (uint32_t i = 0; i < memory->memoryTypeCount; i++)
      if ((types & (1u << i)) && (memory->memoryTypes[i].propertyFlags & flags) == flags)
         return i;
   return -1;
}

static VkResult
make_blend_pipeline(struct g2_interp *in, VkShaderModule vertex_code, VkShaderModule fragment_code)
{
   const VkPipelineShaderStageCreateInfo stages[2] = {
      {
         .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
         .stage = VK_SHADER_STAGE_VERTEX_BIT,
         .module = vertex_code,
         .pName = "main",
      },
      {
         .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
         .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
         .module = fragment_code,
         .pName = "main",
      },
   };
   const VkPipelineVertexInputStateCreateInfo vertex = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
   };
   const VkPipelineInputAssemblyStateCreateInfo assembly = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
      .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
   };
   const VkPipelineViewportStateCreateInfo viewport = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
      .viewportCount = 1,
      .scissorCount = 1,
   };
   const VkPipelineRasterizationStateCreateInfo raster = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
      .polygonMode = VK_POLYGON_MODE_FILL,
      .cullMode = VK_CULL_MODE_NONE,
      .lineWidth = 1.0f,
   };
   const VkPipelineMultisampleStateCreateInfo samples = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
      .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
   };
   const VkPipelineColorBlendAttachmentState attachment = {.colorWriteMask = 0xf};
   const VkPipelineColorBlendStateCreateInfo blend = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
      .attachmentCount = 1,
      .pAttachments = &attachment,
   };
   const VkDynamicState states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
   const VkPipelineDynamicStateCreateInfo dynamic = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
      .dynamicStateCount = 2,
      .pDynamicStates = states,
   };
   const VkPipelineRenderingCreateInfo rendering = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
      .colorAttachmentCount = 1,
      .pColorAttachmentFormats = &in->info.format,
   };
   const VkGraphicsPipelineCreateInfo info = {
      .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
      .pNext = &rendering,
      .stageCount = 2,
      .pStages = stages,
      .pVertexInputState = &vertex,
      .pInputAssemblyState = &assembly,
      .pViewportState = &viewport,
      .pRasterizationState = &raster,
      .pMultisampleState = &samples,
      .pColorBlendState = &blend,
      .pDynamicState = &dynamic,
      .layout = in->layout[PASS_BLEND],
   };
   return in->t->CreateGraphicsPipelines(in->info.device, VK_NULL_HANDLE, 1, &info, NULL,
                                         &in->pipeline[PASS_BLEND]);
}

/* Bindings of every pass: the sampled images, the storage image, the totals. */
static VkResult
make_layout(struct g2_interp *in, unsigned pass, unsigned sampled, unsigned storage_images,
            unsigned buffers, uint32_t params_size)
{
   const VkShaderStageFlags stage =
      pass == PASS_BLEND ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_COMPUTE_BIT;
   VkDescriptorSetLayoutBinding bindings[8];
   const unsigned count = sampled + storage_images + buffers;
   for (unsigned n = 0; n < count; n++)
      bindings[n] = (VkDescriptorSetLayoutBinding){
         .binding = n,
         .descriptorType = n < sampled ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
                           : n < sampled + storage_images ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
                                                          : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
         .descriptorCount = 1,
         .stageFlags = stage,
      };
   const VkDescriptorSetLayoutCreateInfo set_info = {
      .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
      .flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR,
      .bindingCount = count,
      .pBindings = bindings,
   };
   const VkResult result = in->t->CreateDescriptorSetLayout(in->info.device, &set_info, NULL,
                                                            &in->set_layout[pass]);
   if (result != VK_SUCCESS)
      return result;
   const VkPushConstantRange range = {stage, 0, params_size};
   const VkPipelineLayoutCreateInfo layout_info = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
      .setLayoutCount = 1,
      .pSetLayouts = &in->set_layout[pass],
      .pushConstantRangeCount = 1,
      .pPushConstantRanges = &range,
   };
   return in->t->CreatePipelineLayout(in->info.device, &layout_info, NULL, &in->layout[pass]);
}

static bool
make_pipelines(struct g2_interp *in)
{
   const struct vk_device_dispatch_table *t = in->t;
   const VkDevice device = in->info.device;
   const struct {
      const uint32_t *code;
      size_t size;
   } code[PASS_COUNT + 1] = {
      [PASS_LUMA] = {luma_spv, sizeof(luma_spv)},
      [PASS_FLOW] = {flow_spv, sizeof(flow_spv)},
      [PASS_SMOOTH] = {smooth_spv, sizeof(smooth_spv)},
      [PASS_BLEND] = {blend_spv, sizeof(blend_spv)},
      [PASS_COUNT] = {screen_spv, sizeof(screen_spv)},
   };
   VkShaderModule module[PASS_COUNT + 1] = {VK_NULL_HANDLE};

   bool ok =
      make_layout(in, PASS_LUMA, 1, 1, 0, sizeof(struct luma_params)) == VK_SUCCESS &&
      make_layout(in, PASS_FLOW, 4, 1, 0, sizeof(struct flow_params)) == VK_SUCCESS &&
      make_layout(in, PASS_SMOOTH, 1, 1, 1, sizeof(struct smooth_params)) == VK_SUCCESS &&
      make_layout(in, PASS_BLEND, 3, 0, 1, sizeof(struct blend_params)) == VK_SUCCESS;
   for (unsigned i = 0; i < PASS_COUNT + 1 && ok; i++) {
      const VkShaderModuleCreateInfo info = {
         .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
         .codeSize = code[i].size,
         .pCode = code[i].code,
      };
      ok = t->CreateShaderModule(device, &info, NULL, &module[i]) == VK_SUCCESS;
   }
   for (unsigned p = 0; p < PASS_BLEND && ok; p++) {
      const VkComputePipelineCreateInfo info = {
         .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
         .stage =
            {
               .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
               .stage = VK_SHADER_STAGE_COMPUTE_BIT,
               .module = module[p],
               .pName = "main",
            },
         .layout = in->layout[p],
      };
      ok = t->CreateComputePipelines(device, VK_NULL_HANDLE, 1, &info, NULL, &in->pipeline[p]) ==
           VK_SUCCESS;
   }
   if (ok)
      ok = make_blend_pipeline(in, module[PASS_COUNT], module[PASS_BLEND]) == VK_SUCCESS;
   for (unsigned i = 0; i < PASS_COUNT + 1; i++)
      t->DestroyShaderModule(device, module[i], NULL);
   return ok;
}

static bool
make_images(struct g2_interp *in)
{
   const struct vk_device_dispatch_table *t = in->t;
   const VkDevice device = in->info.device;
   VkDeviceSize offset[IMAGE_COUNT], total = 0;
   uint32_t types = ~0u;

   for (unsigned i = 0; i < IMAGE_COUNT; i++) {
      const bool pyramid = i <= IMAGE_PYRAMID1;
      const VkExtent2D size = pyramid ? in->size[0] : in->grid[0];
      const VkImageCreateInfo info = {
         .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
         .imageType = VK_IMAGE_TYPE_2D,
         .format = pyramid ? VK_FORMAT_R8_UNORM : VK_FORMAT_R16G16B16A16_SFLOAT,
         .extent = {size.width, size.height, 1},
         .mipLevels = i == IMAGE_FINAL ? 1 : LEVELS,
         .arrayLayers = 1,
         .samples = VK_SAMPLE_COUNT_1_BIT,
         .tiling = VK_IMAGE_TILING_OPTIMAL,
         .usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                  VK_IMAGE_USAGE_TRANSFER_DST_BIT,
      };
      if (t->CreateImage(device, &info, NULL, &in->image[i]) != VK_SUCCESS)
         return false;
      const VkImageMemoryRequirementsInfo2 req_info = {
         .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_REQUIREMENTS_INFO_2,
         .image = in->image[i],
      };
      VkMemoryRequirements2 req = {.sType = VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2};
      t->GetImageMemoryRequirements2(device, &req_info, &req);
      const VkDeviceSize align = req.memoryRequirements.alignment;
      offset[i] = (total + align - 1) / align * align;
      total = offset[i] + req.memoryRequirements.size;
      types &= req.memoryRequirements.memoryTypeBits;
   }

   const int type = find_memory(in->info.memory, types, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
   const VkMemoryAllocateInfo alloc = {
      .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
      .allocationSize = total,
      .memoryTypeIndex = type,
   };
   if (type < 0 || t->AllocateMemory(device, &alloc, NULL, &in->image_memory) != VK_SUCCESS)
      return false;

   for (unsigned i = 0; i < IMAGE_COUNT; i++) {
      const unsigned levels = i == IMAGE_FINAL ? 1 : LEVELS;
      const VkBindImageMemoryInfo bind = {
         .sType = VK_STRUCTURE_TYPE_BIND_IMAGE_MEMORY_INFO,
         .image = in->image[i],
         .memory = in->image_memory,
         .memoryOffset = offset[i],
      };
      if (t->BindImageMemory2(device, 1, &bind) != VK_SUCCESS)
         return false;
      for (unsigned l = 0; l < levels; l++) {
         const VkImageViewCreateInfo view = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = in->image[i],
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = i <= IMAGE_PYRAMID1 ? VK_FORMAT_R8_UNORM : VK_FORMAT_R16G16B16A16_SFLOAT,
            .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, l, 1, 0, 1},
         };
         if (t->CreateImageView(device, &view, NULL, &in->level[i][l]) != VK_SUCCESS)
            return false;
      }
   }
   return true;
}

static bool
make_totals(struct g2_interp *in)
{
   const struct vk_device_dispatch_table *t = in->t;
   const VkDevice device = in->info.device;
   const VkBufferCreateInfo info = {
      .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
      .size = sizeof(struct totals) * G2_INTERP_SLOTS,
      .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
   };
   if (t->CreateBuffer(device, &info, NULL, &in->totals_buffer) != VK_SUCCESS)
      return false;
   const VkBufferMemoryRequirementsInfo2 req_info = {
      .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_REQUIREMENTS_INFO_2,
      .buffer = in->totals_buffer,
   };
   VkMemoryRequirements2 req = {.sType = VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2};
   t->GetBufferMemoryRequirements2(device, &req_info, &req);
   const int type =
      find_memory(in->info.memory, req.memoryRequirements.memoryTypeBits,
                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
   const VkMemoryAllocateInfo alloc = {
      .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
      .allocationSize = req.memoryRequirements.size,
      .memoryTypeIndex = type,
   };
   if (type < 0 || t->AllocateMemory(device, &alloc, NULL, &in->totals_memory) != VK_SUCCESS)
      return false;
   const VkBindBufferMemoryInfo bind = {
      .sType = VK_STRUCTURE_TYPE_BIND_BUFFER_MEMORY_INFO,
      .buffer = in->totals_buffer,
      .memory = in->totals_memory,
   };
   void *map = NULL;
   if (t->BindBufferMemory2(device, 1, &bind) != VK_SUCCESS ||
       t->MapMemory(device, in->totals_memory, 0, VK_WHOLE_SIZE, 0, &map) != VK_SUCCESS)
      return false;
   in->totals = map;
   return true;
}

struct g2_interp *
panvk_g2_interp_create(const struct g2_interp_info *info)
{
   const struct vk_device_dispatch_table *t = info->table;
   struct g2_interp *in = calloc(1, sizeof(*in));
   if (!in)
      return NULL;
   in->info = *info;
   in->t = t;
   in->pyramid_of[0] = in->pyramid_of[1] = UINT64_MAX;
   for (unsigned l = 0; l < LEVELS; l++) {
      in->size[l].width = info->extent.width / FIRST_SHRINK >> l;
      in->size[l].height = info->extent.height / FIRST_SHRINK >> l;
      in->grid[l].width = in->size[0].width / BLOCK >> l;
      in->grid[l].height = in->size[0].height / BLOCK >> l;
   }
   const VkSamplerCreateInfo sampler = {
      .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
      .magFilter = VK_FILTER_LINEAR,
      .minFilter = VK_FILTER_LINEAR,
      .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
      .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
      .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
      .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
   };
   const VkQueryPoolCreateInfo queries = {
      .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
      .queryType = VK_QUERY_TYPE_TIMESTAMP,
      .queryCount = QUERIES * G2_INTERP_SLOTS,
   };
   /* The smallest level still needs a vector. */
   if (!in->grid[LEVELS - 1].width || !in->grid[LEVELS - 1].height ||
       t->CreateSampler(info->device, &sampler, NULL, &in->sampler) != VK_SUCCESS ||
       t->CreateQueryPool(info->device, &queries, NULL, &in->queries) != VK_SUCCESS ||
       !make_pipelines(in) || !make_images(in) || !make_totals(in)) {
      panvk_g2_interp_destroy(in);
      return NULL;
   }
   return in;
}

void
panvk_g2_interp_destroy(struct g2_interp *in)
{
   if (!in)
      return;
   const struct vk_device_dispatch_table *t = in->t;
   const VkDevice device = in->info.device;
   for (unsigned p = 0; p < PASS_COUNT; p++) {
      t->DestroyPipeline(device, in->pipeline[p], NULL);
      t->DestroyPipelineLayout(device, in->layout[p], NULL);
      t->DestroyDescriptorSetLayout(device, in->set_layout[p], NULL);
   }
   for (unsigned i = 0; i < IMAGE_COUNT; i++) {
      for (unsigned l = 0; l < LEVELS; l++)
         t->DestroyImageView(device, in->level[i][l], NULL);
      t->DestroyImage(device, in->image[i], NULL);
   }
   t->DestroyBuffer(device, in->totals_buffer, NULL);
   t->FreeMemory(device, in->totals_memory, NULL);
   t->FreeMemory(device, in->image_memory, NULL);
   t->DestroyQueryPool(device, in->queries, NULL);
   t->DestroySampler(device, in->sampler, NULL);
   free(in);
}

static void
barrier(struct g2_interp *in, VkCommandBuffer cmd, VkPipelineStageFlags2 from,
        VkPipelineStageFlags2 to)
{
   const VkMemoryBarrier2 memory = {
      .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
      .srcStageMask = from,
      .srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT,
      .dstStageMask = to,
      .dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT,
   };
   const VkDependencyInfo dep = {
      .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
      .memoryBarrierCount = 1,
      .pMemoryBarriers = &memory,
   };
   in->t->CmdPipelineBarrier2(cmd, &dep);
}

/* Binds a pass in the order make_layout gave its bindings. The first `frames` sampled views are
 * frames, the others our own images; slot < 0: the pass has no totals. */
static void
bind(struct g2_interp *in, VkCommandBuffer cmd, unsigned pass, const VkImageView *sampled,
     unsigned sampled_count, unsigned frames, VkImageView storage, int slot, const void *params,
     uint32_t params_size)
{
   const VkPipelineBindPoint point =
      pass == PASS_BLEND ? VK_PIPELINE_BIND_POINT_GRAPHICS : VK_PIPELINE_BIND_POINT_COMPUTE;
   const VkDescriptorBufferInfo buffer = {
      .buffer = in->totals_buffer,
      .offset = slot < 0 ? 0 : slot * sizeof(struct totals),
      .range = sizeof(struct totals),
   };
   VkWriteDescriptorSet writes[8];
   VkDescriptorImageInfo images[8];
   unsigned count = 0;
   for (; count < sampled_count + (storage ? 1 : 0); count++) {
      const bool is_sampled = count < sampled_count;
      images[count] = (VkDescriptorImageInfo){
         .sampler = is_sampled ? in->sampler : VK_NULL_HANDLE,
         .imageView = is_sampled ? sampled[count] : storage,
         .imageLayout = count < frames ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                                       : VK_IMAGE_LAYOUT_GENERAL,
      };
      writes[count] = (VkWriteDescriptorSet){
         .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
         .dstBinding = count,
         .descriptorCount = 1,
         .descriptorType = is_sampled ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
                                      : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
         .pImageInfo = &images[count],
      };
   }
   if (slot >= 0) {
      writes[count] = (VkWriteDescriptorSet){
         .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
         .dstBinding = count,
         .descriptorCount = 1,
         .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
         .pBufferInfo = &buffer,
      };
      count++;
   }
   in->t->CmdBindPipeline(cmd, point, in->pipeline[pass]);
   in->t->CmdPushDescriptorSetKHR(cmd, point, in->layout[pass], 0, count, writes);
   in->t->CmdPushConstants(cmd, in->layout[pass],
                           pass == PASS_BLEND ? VK_SHADER_STAGE_FRAGMENT_BIT
                                              : VK_SHADER_STAGE_COMPUTE_BIT,
                           0, params_size, params);
}

static void
timestamp(struct g2_interp *in, VkCommandBuffer cmd, unsigned slot, unsigned index)
{
   in->t->CmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, in->queries,
                             QUERIES * slot + index);
}

static void
dispatch(struct g2_interp *in, VkCommandBuffer cmd, VkExtent2D size)
{
   in->t->CmdDispatch(cmd, (size.width + 7) / 8, (size.height + 7) / 8, 1);
}

static void
record_pyramid(struct g2_interp *in, VkCommandBuffer cmd, VkImageView frame, unsigned which)
{
   for (unsigned l = 0; l < LEVELS; l++) {
      const VkExtent2D from = l ? in->size[l - 1] : in->info.extent;
      const struct luma_params params = {
         .source_texel = {1.0f / from.width, 1.0f / from.height},
         .size = {in->size[l].width, in->size[l].height},
         .first = l ? 0 : in->info.srgb ? 2 : 1,
      };
      bind(in, cmd, PASS_LUMA, l ? &in->level[which][l - 1] : &frame, 1, l ? 0 : 1,
           in->level[which][l], -1, &params, sizeof(params));
      dispatch(in, cmd, in->size[l]);
      barrier(in, cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
   }
}

static void
record_first_use(struct g2_interp *in, VkCommandBuffer cmd)
{
   const struct vk_device_dispatch_table *t = in->t;
   const VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0,
                                          1};
   VkImageMemoryBarrier2 barriers[IMAGE_COUNT];
   for (unsigned i = 0; i < IMAGE_COUNT; i++)
      barriers[i] = (VkImageMemoryBarrier2){
         .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
         .srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
         .dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
         .dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT,
         .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
         .newLayout = VK_IMAGE_LAYOUT_GENERAL,
         .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
         .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
         .image = in->image[i],
         .subresourceRange = range,
      };
   const VkDependencyInfo dep = {
      .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
      .imageMemoryBarrierCount = IMAGE_COUNT,
      .pImageMemoryBarriers = barriers,
   };
   t->CmdPipelineBarrier2(cmd, &dep);
   const VkClearColorValue zero = {{0}};
   t->CmdClearColorImage(cmd, in->image[IMAGE_FINAL], VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &range);
}

void
panvk_g2_interp_record(struct g2_interp *in, VkCommandBuffer cmd, unsigned slot,
                       VkImageView previous, uint64_t previous_number, VkImageView current,
                       uint64_t current_number, VkImageView out)
{
   const struct vk_device_dispatch_table *t = in->t;
   const VkExtent2D extent = in->info.extent;

   t->CmdResetQueryPool(cmd, in->queries, QUERIES * slot, QUERIES);
   if (!in->cleared)
      record_first_use(in, cmd);
   in->cleared = true;
   t->CmdFillBuffer(cmd, in->totals_buffer, slot * sizeof(struct totals), sizeof(struct totals), 0);
   barrier(in, cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT);
   timestamp(in, cmd, slot, 0);

   const unsigned old = in->pyramid_of[0] == previous_number ? 0 : 1, new = !old;
   if (in->pyramid_of[old] != previous_number)
      record_pyramid(in, cmd, previous, old);
   record_pyramid(in, cmd, current, new);
   in->pyramid_of[old] = previous_number;
   in->pyramid_of[new] = current_number;
   timestamp(in, cmd, slot, 1);

   for (int l = LEVELS - 1; l >= 0; l--) {
      const bool coarsest = l == LEVELS - 1;
      const VkExtent2D coarse = in->grid[coarsest ? l : l + 1];
      const struct flow_params params = {
         .texel = {1.0f / in->size[l].width, 1.0f / in->size[l].height},
         .grid = {in->grid[l].width, in->grid[l].height},
         .coarse_grid = {coarse.width, coarse.height},
         .history_grid = {in->grid[0].width, in->grid[0].height},
         .pixels = FIRST_SHRINK << l,
         .coarsest = coarsest,
         .finest = l == 0,
      };
      const VkImageView sampled[4] = {
         in->level[old][l],
         in->level[new][l],
         coarsest ? in->level[IMAGE_FINAL][0] : in->level[IMAGE_FLOW][l + 1],
         in->level[IMAGE_FINAL][0],
      };
      bind(in, cmd, PASS_FLOW, sampled, 4, 0, in->level[IMAGE_FLOW][l], -1, &params,
           sizeof(params));
      dispatch(in, cmd, in->grid[l]);
      barrier(in, cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
   }

   timestamp(in, cmd, slot, 2);
   const struct smooth_params smooth = {.grid = {in->grid[0].width, in->grid[0].height}};
   bind(in, cmd, PASS_SMOOTH, &in->level[IMAGE_FLOW][0], 1, 0, in->level[IMAGE_FINAL][0], slot,
        &smooth, sizeof(smooth));
   dispatch(in, cmd, in->grid[0]);
   barrier(in, cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
           VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
              VK_PIPELINE_STAGE_2_HOST_BIT);
   timestamp(in, cmd, slot, 3);

   const VkRenderingAttachmentInfo colour = {
      .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
      .imageView = out,
      .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
      .loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
      .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
   };
   const VkRenderingInfo rendering = {
      .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
      .renderArea = {{0, 0}, extent},
      .layerCount = 1,
      .colorAttachmentCount = 1,
      .pColorAttachments = &colour,
   };
   const VkViewport viewport = {0, 0, extent.width, extent.height, 0, 1};
   const VkRect2D scissor = {{0, 0}, extent};
   const struct blend_params params = {
      .pixel = {1.0f / extent.width, 1.0f / extent.height},
      .block = {1.0f / (FIRST_SHRINK * BLOCK), 1.0f / (FIRST_SHRINK * BLOCK)},
      .grid = {in->grid[0].width, in->grid[0].height},
      .cut = CUT_DIFFERENCE * DIFFERENCE_UNIT * in->grid[0].width * in->grid[0].height,
      .show = in->info.show_vectors,
   };
   const VkImageView sampled[3] = {previous, current, in->level[IMAGE_FINAL][0]};
   t->CmdBeginRendering(cmd, &rendering);
   t->CmdSetViewport(cmd, 0, 1, &viewport);
   t->CmdSetScissor(cmd, 0, 1, &scissor);
   bind(in, cmd, PASS_BLEND, sampled, 3, 2, VK_NULL_HANDLE, slot, &params, sizeof(params));
   t->CmdDraw(cmd, 3, 1, 0, 0);
   t->CmdEndRendering(cmd);
   timestamp(in, cmd, slot, 4);
   in->used[slot] = true;
}

bool
panvk_g2_interp_stats(struct g2_interp *in, unsigned slot, struct g2_interp_stats *stats)
{
   if (!in->used[slot])
      return false;
   const float blocks = in->grid[0].width * in->grid[0].height;
   const float difference = in->totals[slot].difference / DIFFERENCE_UNIT / blocks;
   *stats = (struct g2_interp_stats){
      .difference = difference,
      .moving = in->totals[slot].moving / blocks,
      .cut = difference > CUT_DIFFERENCE,
   };
   uint64_t time[QUERIES];
   if (in->t->GetQueryPoolResults(in->info.device, in->queries, QUERIES * slot, QUERIES,
                                  sizeof(time), time, sizeof(time[0]),
                                  VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
      stats->gpu_ms = (time[QUERIES - 1] - time[0]) * in->info.tick_ms;
      for (unsigned i = 0; i < G2_INTERP_PARTS; i++)
         stats->part_ms[i] = (time[i + 1] - time[i]) * in->info.tick_ms;
   }
   return true;
}
