/* Draws with a geometry shader, tessellation or both on the stand-in GPU (fakekbase.c): every way a draw can come, with
 * shaders of every kind the driver tells apart. Nothing is executed, so this shows that the pipelines compile and that the command
 * buffers record and submit (with an assert-enabled driver: without tripping one), not that anything is drawn.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>
#include "vs.h"
#include "fs.h"
#include "gs_strip.h"
#include "gs_dynamic.h"
#include "gs_store.h"
#include "gs_adj.h"
#include "tcs_tri.h"
#include "tcs_quad.h"
#include "tcs_one.h"
#include "tes_tri.h"
#include "tes_quad.h"
#include "tes_line.h"
#include "tes_point.h"

#define VK(call) do { const VkResult r = (call); if (r != VK_SUCCESS) { printf("FAIL %s: %d\n", #call, r); \
   exit(1); } } while (0)

static VkDevice dev;
static VkPipelineLayout layout;

static VkShaderModule
module(const uint32_t *code, size_t size)
{
   VkShaderModule m;
   VK(vkCreateShaderModule(dev, &(VkShaderModuleCreateInfo){VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, NULL, 0, size,
                                                            code}, NULL, &m));
   return m;
}

/* patch: vertices in one, negative with the domain's origin at the lower left */
static VkPipeline
tess_pipeline(VkShaderModule vs, VkShaderModule tcs, VkShaderModule tes, VkShaderModule gs, VkShaderModule fs,
              VkPrimitiveTopology topology, int patch)
{
   VkPipelineShaderStageCreateInfo stages[5];
   uint32_t n = 0;
   const struct { VkShaderStageFlagBits stage; VkShaderModule m; } in[] = {
      {VK_SHADER_STAGE_VERTEX_BIT, vs}, {VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT, tcs},
      {VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT, tes}, {VK_SHADER_STAGE_GEOMETRY_BIT, gs},
      {VK_SHADER_STAGE_FRAGMENT_BIT, fs}};
   for (uint32_t i = 0; i < 5; i++)
      if (in[i].m)
         stages[n++] = (VkPipelineShaderStageCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0,
                                                         in[i].stage, in[i].m, "main"};
   const bool list = topology == VK_PRIMITIVE_TOPOLOGY_POINT_LIST || topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST ||
                     topology == VK_PRIMITIVE_TOPOLOGY_PATCH_LIST;
   const VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
   const VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
   const VkPipelineColorBlendAttachmentState blend = {.colorWriteMask = 0xf};
   VkPipeline p;
   VK(vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &(VkGraphicsPipelineCreateInfo){
      .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
      .pNext = &(VkPipelineRenderingCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, NULL, 0, 1, &format},
      .stageCount = n, .pStages = stages,
      .pVertexInputState = &(VkPipelineVertexInputStateCreateInfo){
         VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, NULL, 0,
         2, (VkVertexInputBindingDescription[]){{0, 16, VK_VERTEX_INPUT_RATE_VERTEX},
                                                {1, 16, VK_VERTEX_INPUT_RATE_INSTANCE}},
         2, (VkVertexInputAttributeDescription[]){{0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0},
                                                  {1, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0}}},
      .pInputAssemblyState = &(VkPipelineInputAssemblyStateCreateInfo){
         VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, NULL, 0, topology, !list},
      .pTessellationState = &(VkPipelineTessellationStateCreateInfo){
         VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_STATE_CREATE_INFO,
         &(VkPipelineTessellationDomainOriginStateCreateInfo){
            VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_DOMAIN_ORIGIN_STATE_CREATE_INFO, NULL,
            patch < 0 ? VK_TESSELLATION_DOMAIN_ORIGIN_LOWER_LEFT : VK_TESSELLATION_DOMAIN_ORIGIN_UPPER_LEFT},
         0, abs(patch)},
      .pViewportState = &(VkPipelineViewportStateCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
                                                             NULL, 0, 1, NULL, 1, NULL},
      .pRasterizationState = &(VkPipelineRasterizationStateCreateInfo){
         .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .rasterizerDiscardEnable = !fs,
         .cullMode = tes ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE, .lineWidth = 1},
      .pMultisampleState = &(VkPipelineMultisampleStateCreateInfo){
         VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1},
      .pColorBlendState = &(VkPipelineColorBlendStateCreateInfo){
         .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1,
         .pAttachments = &blend},
      .pDynamicState = &(VkPipelineDynamicStateCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, NULL,
                                                           0, 2, dyn},
      .layout = layout}, NULL, &p));
   return p;
}

static VkPipeline
pipeline(VkShaderModule vs, VkShaderModule gs, VkShaderModule fs, VkPrimitiveTopology topology)
{
   return tess_pipeline(vs, VK_NULL_HANDLE, VK_NULL_HANDLE, gs, fs, topology, 1);
}

static VkShaderStageFlags push_stages;

static uint32_t
memory_type(VkPhysicalDevice phys, uint32_t bits, VkMemoryPropertyFlags want)
{
   VkPhysicalDeviceMemoryProperties mp;
   vkGetPhysicalDeviceMemoryProperties(phys, &mp);
   for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
      if (bits >> i & 1 && (mp.memoryTypes[i].propertyFlags & want) == want)
         return i;
   printf("FAIL no memory type\n");
   exit(1);
}

static VkBuffer buffer;
#define INDIRECT 4096 /* where things are in it; the vertices are at 0 */
#define COUNT 8192
#define INDICES 12288
#define STORAGE 16384
#define SIZE 65536

static void
state(VkCommandBuffer c, VkPipeline p, VkDescriptorSet set)
{
   vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
   vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 1, (uint32_t[]){256});
   vkCmdPushConstants(c, layout, push_stages, 0, 16, (float[]){1, 1, 1, 1});
   vkCmdBindVertexBuffers(c, 0, 2, (VkBuffer[]){buffer, buffer}, (VkDeviceSize[]){0, 1024});
   vkCmdSetViewport(c, 0, 1, &(VkViewport){0, 0, 256, 256, 0, 1});
   vkCmdSetScissor(c, 0, 1, &(VkRect2D){{0, 0}, {256, 256}});
}

static void
draws(VkCommandBuffer c)
{
   vkCmdDraw(c, 12, 1, 0, 0);
   vkCmdDraw(c, 13, 3, 4, 5);
   vkCmdDraw(c, 1, 1, 0, 0); /* no primitive but for points */
   vkCmdBindIndexBuffer(c, buffer, INDICES, VK_INDEX_TYPE_UINT16);
   vkCmdDrawIndexed(c, 24, 2, 6, -1, 2);
   vkCmdBindIndexBuffer(c, buffer, INDICES, VK_INDEX_TYPE_UINT32);
   vkCmdDrawIndexed(c, 24, 1, 0, 0, 0);
   vkCmdDrawIndirect(c, buffer, INDIRECT, 1, 16);
   vkCmdDrawIndirect(c, buffer, INDIRECT, 3, 32);
   vkCmdDrawIndexedIndirect(c, buffer, INDIRECT, 3, 20);
   vkCmdDrawIndirectCount(c, buffer, INDIRECT, buffer, COUNT, 3, 16);
   vkCmdDrawIndexedIndirectCount(c, buffer, INDIRECT, buffer, COUNT, 3, 20);
}

int
main(void)
{
   setvbuf(stdout, NULL, _IOLBF, 0);
   const VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3};
   VkInstance instance;
   VK(vkCreateInstance(&(VkInstanceCreateInfo){VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app}, NULL,
                       &instance));
   uint32_t n = 1;
   VkPhysicalDevice phys;
   VK(vkEnumeratePhysicalDevices(instance, &n, &phys));

   VkPhysicalDeviceVulkan13Features have13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
   VkPhysicalDeviceVulkan12Features have12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &have13};
   VkPhysicalDeviceVulkan11Features have11 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES, &have12};
   VkPhysicalDeviceFeatures2 have = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &have11};
   vkGetPhysicalDeviceFeatures2(phys, &have);
   VkPhysicalDeviceProperties props;
   vkGetPhysicalDeviceProperties(phys, &props);
   const bool want = !getenv("EXPECT_NO_GS"), tess = !getenv("EXPECT_NO_TESS");
   if (have.features.geometryShader != want || !props.limits.maxGeometryOutputVertices == want) {
      printf("FAIL geometryShader %u, %u vertices\n", have.features.geometryShader,
             props.limits.maxGeometryOutputVertices);
      return 1;
   }
   printf("ok   geometryShader %u\n", have.features.geometryShader);
   if (have.features.tessellationShader != tess || !props.limits.maxTessellationGenerationLevel == tess) {
      printf("FAIL tessellationShader %u, level %u\n", have.features.tessellationShader,
             props.limits.maxTessellationGenerationLevel);
      return 1;
   }
   printf("ok   tessellationShader %u\n", have.features.tessellationShader);
   if (!want && !tess)
      return 0;

   VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
                                           .dynamicRendering = true, .synchronization2 = true};
   VkPhysicalDeviceVulkan12Features f12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &f13,
                                           .drawIndirectCount = true};
   VkPhysicalDeviceVulkan11Features f11 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES, &f12,
                                           .shaderDrawParameters = true};
   VkPhysicalDeviceFeatures2 f = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &f11,
      {.geometryShader = want, .tessellationShader = tess, .multiDrawIndirect = true, .drawIndirectFirstInstance = true,
       .vertexPipelineStoresAndAtomics = true, .shaderTessellationAndGeometryPointSize = true}};
   const float priority = 1;
   VK(vkCreateDevice(phys, &(VkDeviceCreateInfo){.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &f,
      .queueCreateInfoCount = 1, .pQueueCreateInfos = &(VkDeviceQueueCreateInfo){
         VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, NULL, 0, 0, 1, &priority}}, NULL, &dev));
   VkQueue queue;
   vkGetDeviceQueue(dev, 0, 0, &queue);

   VkMemoryRequirements req;
   VkDeviceMemory mem;
   uint32_t *map;
   VK(vkCreateBuffer(dev, &(VkBufferCreateInfo){.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = SIZE,
      .usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
               VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT}, NULL, &buffer));
   vkGetBufferMemoryRequirements(dev, buffer, &req);
   VK(vkAllocateMemory(dev, &(VkMemoryAllocateInfo){VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, req.size,
      memory_type(phys, req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)}, NULL, &mem));
   VK(vkBindBufferMemory(dev, buffer, mem, 0));
   VK(vkMapMemory(dev, mem, 0, VK_WHOLE_SIZE, 0, (void **)&map));
   for (uint32_t i = 0; i < SIZE / 4; i++)
      map[i] = i % 7 == 6 ? 0xffffffff : i % 5 + 1;

   VkImage image;
   VkImageView view;
   VkDeviceMemory imem;
   VK(vkCreateImage(dev, &(VkImageCreateInfo){.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
      .imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_R8G8B8A8_UNORM, .extent = {256, 256, 1}, .mipLevels = 1,
      .arrayLayers = 2, .samples = 1, .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT},
      NULL, &image));
   vkGetImageMemoryRequirements(dev, image, &req);
   VK(vkAllocateMemory(dev, &(VkMemoryAllocateInfo){VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, req.size,
      memory_type(phys, req.memoryTypeBits, 0)}, NULL, &imem));
   VK(vkBindImageMemory(dev, image, imem, 0));
   const VkImageSubresourceRange all = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 2};
   VK(vkCreateImageView(dev, &(VkImageViewCreateInfo){.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
      .image = image, .viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY, .format = VK_FORMAT_R8G8B8A8_UNORM,
      .subresourceRange = all}, NULL, &view));

   const VkShaderStageFlags vg = push_stages =
      VK_SHADER_STAGE_VERTEX_BIT | (want ? VK_SHADER_STAGE_GEOMETRY_BIT : 0) |
      (tess ? VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT | VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT : 0);
   VkDescriptorSetLayout dsl;
   VkDescriptorPool pool;
   VkDescriptorSet set;
   VK(vkCreateDescriptorSetLayout(dev, &(VkDescriptorSetLayoutCreateInfo){
      VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, NULL, 0, 2, (VkDescriptorSetLayoutBinding[]){
         {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, vg}, {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, vg}}}, NULL,
      &dsl));
   VK(vkCreateDescriptorPool(dev, &(VkDescriptorPoolCreateInfo){VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, NULL, 0,
      1, 2, (VkDescriptorPoolSize[]){{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1},
                                     {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}}}, NULL, &pool));
   VK(vkAllocateDescriptorSets(dev, &(VkDescriptorSetAllocateInfo){VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, NULL,
                                                                   pool, 1, &dsl}, &set));
   vkUpdateDescriptorSets(dev, 2, (VkWriteDescriptorSet[]){
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, set, 0, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, NULL,
       &(VkDescriptorBufferInfo){buffer, 0, 256}},
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, set, 1, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, NULL,
       &(VkDescriptorBufferInfo){buffer, STORAGE, 4096}}}, 0, NULL);
   VK(vkCreatePipelineLayout(dev, &(VkPipelineLayoutCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, NULL, 0,
      1, &dsl, 1, &(VkPushConstantRange){vg, 0, 16}}, NULL, &layout));

#define M(name) module(name, sizeof(name))
   const VkShaderModule vs = M(vs_code), fs = M(fs_code);
   const VkShaderModule none = VK_NULL_HANDLE;
   struct { const char *name; VkPipeline p; } p[20];
   uint32_t count = 0;
#define ADD(what, ...) (p[count].name = what, p[count++].p = __VA_ARGS__)
   if (want) {
      const VkShaderModule strip = M(gs_strip_code), dynamic = M(gs_dynamic_code), store = M(gs_store_code),
                           adj = M(gs_adj_code);
      ADD("points to strips", pipeline(vs, strip, fs, VK_PRIMITIVE_TOPOLOGY_POINT_LIST));
      ADD("as many triangles as the data says", pipeline(vs, dynamic, fs, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST));
      ADD("the same from strips", pipeline(vs, dynamic, fs, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP));
      ADD("the same from fans", pipeline(vs, dynamic, fs, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN));
      ADD("stores and layers", pipeline(vs, store, fs, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST));
      ADD("stores without rasterization", pipeline(vs, store, none, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP));
      ADD("line strips with adjacency to points", pipeline(vs, adj, fs, VK_PRIMITIVE_TOPOLOGY_LINE_STRIP_WITH_ADJACENCY));
   }
   if (tess) {
      const VkPrimitiveTopology list = VK_PRIMITIVE_TOPOLOGY_PATCH_LIST;
      const VkShaderModule c3 = M(tcs_tri_code), c4 = M(tcs_quad_code), c1 = M(tcs_one_code), tri = M(tes_tri_code),
                           quad = M(tes_quad_code), line = M(tes_line_code), point = M(tes_point_code);
      ADD("tessellated triangles", tess_pipeline(vs, c3, tri, none, fs, list, 3));
      ADD("the same from the lower left", tess_pipeline(vs, c3, tri, none, fs, list, -3));
      ADD("tessellated quads", tess_pipeline(vs, c4, quad, none, fs, list, 4));
      ADD("isolines, five vertices to one", tess_pipeline(vs, c1, line, none, fs, list, 5));
      ADD("points of triangles", tess_pipeline(vs, c3, point, none, fs, list, 3));
      ADD("tessellation without rasterization", tess_pipeline(vs, c1, quad, none, none, list, 4));
      if (want) {
         ADD("tessellated triangles to as many as the data says",
             tess_pipeline(vs, c3, tri, M(gs_dynamic_code), fs, list, 3));
         ADD("tessellated quads to stores and layers", tess_pipeline(vs, c4, quad, M(gs_store_code), fs, list, -4));
         ADD("tessellated points to strips", tess_pipeline(vs, c3, point, M(gs_strip_code), fs, list, 3));
      }
   }
   const VkPipeline plain = pipeline(vs, VK_NULL_HANDLE, fs, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
   printf("ok   %u pipelines\n", count);

   VkCommandPool cp;
   VkCommandBuffer c, second;
   VkFence fence;
   VK(vkCreateCommandPool(dev, &(VkCommandPoolCreateInfo){VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL,
      VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT}, NULL, &cp));
   VK(vkAllocateCommandBuffers(dev, &(VkCommandBufferAllocateInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL,
                                                                   cp, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1}, &c));
   VK(vkAllocateCommandBuffers(dev, &(VkCommandBufferAllocateInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL,
                                                                   cp, VK_COMMAND_BUFFER_LEVEL_SECONDARY, 1}, &second));
   VK(vkCreateFence(dev, &(VkFenceCreateInfo){VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}, NULL, &fence));

   /* One pipeline a pass, then all of them in one, the second time over in a secondary command buffer. */
   const VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
   for (uint32_t t = 0; t < count + 2; t++) {
      const bool in_second = t == count + 1;
      const VkRenderingAttachmentInfo color = {.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = view,
         .imageLayout = VK_IMAGE_LAYOUT_GENERAL, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
         .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
      VkCommandBuffer d = c;
      VK(vkResetCommandBuffer(c, 0));
      if (in_second) {
         d = second;
         VK(vkBeginCommandBuffer(second, &(VkCommandBufferBeginInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
            .flags = VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT,
            .pInheritanceInfo = &(VkCommandBufferInheritanceInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO,
               &(VkCommandBufferInheritanceRenderingInfo){
                  .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_RENDERING_INFO, .colorAttachmentCount = 1,
                  .pColorAttachmentFormats = &format, .rasterizationSamples = 1}}}));
      } else {
         VK(vkBeginCommandBuffer(c, &(VkCommandBufferBeginInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}));
         vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0,
                              NULL, 1, &(VkImageMemoryBarrier){.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                                 .newLayout = VK_IMAGE_LAYOUT_GENERAL, .image = image, .subresourceRange = all});
         vkCmdBeginRendering(c, &(VkRenderingInfo){.sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
            .renderArea = {{0, 0}, {256, 256}}, .layerCount = 2, .colorAttachmentCount = 1,
            .pColorAttachments = &color});
      }
      for (uint32_t i = 0; i < count; i++) {
         if (t < count && i != t)
            continue;
         state(d, p[i].p, set);
         draws(d);
         /* The driver's own draw in between, and one without a geometry shader. */
         vkCmdClearAttachments(d, 1, &(VkClearAttachment){VK_IMAGE_ASPECT_COLOR_BIT, 0}, 1,
                               &(VkClearRect){{{8, 8}, {40, 40}}, 0, 1});
         vkCmdDraw(d, 12, 1, 0, 0);
         state(d, plain, set);
         vkCmdDraw(d, 12, 1, 0, 0);
         vkCmdDrawIndirect(d, buffer, INDIRECT, 3, 32);
      }
      if (t >= count) { /* more than the queues can keep apart by counting */
         for (uint32_t i = 0; i < 600; i++) {
            if (i % 300 == 0)
               state(d, p[i ? count - 1 : 1].p, set);
            vkCmdDraw(d, 12, 1, i % 300, 0);
         }
      }
      if (in_second) {
         VK(vkEndCommandBuffer(second));
         VK(vkBeginCommandBuffer(c, &(VkCommandBufferBeginInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}));
         vkCmdBeginRendering(c, &(VkRenderingInfo){.sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
            .flags = VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT, .renderArea = {{0, 0}, {256, 256}},
            .layerCount = 2, .colorAttachmentCount = 1, .pColorAttachments = &color});
         vkCmdExecuteCommands(c, 1, &second);
      }
      vkCmdEndRendering(c);
      /* What these shaders wrote, for the host. */
      vkCmdPipelineBarrier(c, (want ? VK_PIPELINE_STAGE_GEOMETRY_SHADER_BIT : 0) |
                           (tess ? VK_PIPELINE_STAGE_TESSELLATION_CONTROL_SHADER_BIT : 0), VK_PIPELINE_STAGE_HOST_BIT, 0, 1,
                           &(VkMemoryBarrier){VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_SHADER_WRITE_BIT,
                                              VK_ACCESS_HOST_READ_BIT}, 0, NULL, 0, NULL);
      VK(vkEndCommandBuffer(c));
      VK(vkQueueSubmit(queue, 1, &(VkSubmitInfo){.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1,
                                                 .pCommandBuffers = &c}, fence));
      VK(vkWaitForFences(dev, 1, &fence, true, 5000000000ull));
      VK(vkResetFences(dev, 1, &fence));
      printf("ok   %s\n", t < count ? p[t].name : in_second ? "all of them, secondary" : "all of them");
   }
   printf("all passed\n");
   return 0;
}
