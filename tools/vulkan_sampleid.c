/* Shading per sample: does every sample get its own gl_SampleID, gl_SamplePosition, sample-qualified input?
 *
 * usage: vulkan_sampleid <driver.so> [out file]
 * 1, 2, 4 and 8 samples, those the driver has; the shaders are in fixtures/sampleid/sampleid.glsl. The shaders with
 * gl_SampleID and the qualifier have to run per sample without sampleShadingEnable, fs2 only with it. fs4 is centroid and fs5
 * the slopes, both at the edge of a triangle. Prints what the
 * samples of a pixel got, and SID_RESULT. The out file is for cmp, the positions are the standard ones.
 */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
#include <dlfcn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sampleid_spv.h"

#define CHECK(call) do { VkResult r_ = (call); if (r_ != VK_SUCCESS) { \
   fprintf(stderr, "%s failed: %d\n", #call, r_); exit(1); } } while (0)

#define FUNCS(F) F(vkGetDeviceQueue) F(vkCreateBuffer) F(vkGetBufferMemoryRequirements) F(vkAllocateMemory) \
   F(vkBindBufferMemory) F(vkMapMemory) F(vkCreateImage) F(vkGetImageMemoryRequirements) F(vkBindImageMemory) \
   F(vkCreateImageView) F(vkCreateRenderPass) F(vkCreateFramebuffer) F(vkCreateShaderModule) F(vkCreateSampler) \
   F(vkCreateDescriptorSetLayout) F(vkCreateDescriptorPool) F(vkAllocateDescriptorSets) F(vkUpdateDescriptorSets) \
   F(vkCreatePipelineLayout) F(vkCreateGraphicsPipelines) F(vkCreateComputePipelines) F(vkCreateCommandPool) \
   F(vkAllocateCommandBuffers) F(vkBeginCommandBuffer) F(vkEndCommandBuffer) F(vkCmdPipelineBarrier) \
   F(vkCmdBeginRenderPass) F(vkCmdEndRenderPass) F(vkCmdBindPipeline) F(vkCmdDraw) F(vkCmdBindDescriptorSets) \
   F(vkCmdPushConstants) F(vkCmdDispatch) F(vkCreateFence) F(vkResetFences) F(vkWaitForFences) F(vkQueueSubmit)
#define F(n) static PFN_##n n;
FUNCS(F)
#undef F

#define W 16
static VkDevice dev;
static VkPhysicalDeviceMemoryProperties mp;
struct code { const uint32_t *words; size_t size; };

static uint32_t
memory_type(uint32_t bits, VkMemoryPropertyFlags want)
{
   for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
      if (bits >> i & 1 && (mp.memoryTypes[i].propertyFlags & want) == want)
         return i;
   fprintf(stderr, "no memory type\n");
   exit(1);
}

static VkBuffer
buffer(VkDeviceSize size, VkBufferUsageFlags usage, void **map)
{
   VkBufferCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size, .usage = usage};
   VkBuffer b;
   VkMemoryRequirements req;
   VkDeviceMemory mem;
   CHECK(vkCreateBuffer(dev, &bi, NULL, &b));
   vkGetBufferMemoryRequirements(dev, b, &req);
   VkMemoryAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size,
      .memoryTypeIndex = memory_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                         VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
   CHECK(vkAllocateMemory(dev, &ai, NULL, &mem));
   CHECK(vkBindBufferMemory(dev, b, mem, 0));
   CHECK(vkMapMemory(dev, mem, 0, VK_WHOLE_SIZE, 0, map));
   memset(*map, 0, size);
   return b;
}

static VkShaderModule
module(const struct code *c)
{
   VkShaderModuleCreateInfo mi = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = c->size,
                                  .pCode = c->words};
   VkShaderModule m;
   CHECK(vkCreateShaderModule(dev, &mi, NULL, &m));
   return m;
}

int
main(int argc, char **argv)
{
   setvbuf(stdout, NULL, _IOLBF, 0);
   void *library = argc > 1 ? dlopen(argv[1], RTLD_NOW | RTLD_LOCAL) : NULL;
   if (!library) { fprintf(stderr, "usage: %s driver.so [out] (%s)\n", argv[0], argc > 1 ? dlerror() : ""); return 2; }
   PFN_vkGetInstanceProcAddr get = (PFN_vkGetInstanceProcAddr)dlsym(library, "vk_icdGetInstanceProcAddr");
   PFN_vkCreateInstance create = NULL;
   if (!get) {
      hwvulkan_device_t *hal = NULL;
      hwvulkan_module_t *mod = dlsym(library, HAL_MODULE_INFO_SYM_AS_STR);
      if (!mod || mod->common.methods->open(&mod->common, HWVULKAN_DEVICE_0, (hw_device_t **)&hal)) return 1;
      get = hal->GetInstanceProcAddr;
      create = hal->CreateInstance;
   }
   if (!create) create = (PFN_vkCreateInstance)get(NULL, "vkCreateInstance");
   const VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "g2_sid",
                                  .apiVersion = VK_API_VERSION_1_2};
   const VkInstanceCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
   VkInstance instance;
   CHECK(create(&ici, NULL, &instance));
#define I(n) PFN_##n n = (PFN_##n)get(instance, #n)
   I(vkEnumeratePhysicalDevices); I(vkGetPhysicalDeviceMemoryProperties); I(vkGetPhysicalDeviceImageFormatProperties);
   I(vkCreateDevice); I(vkGetDeviceProcAddr);
   uint32_t n = 1;
   VkPhysicalDevice phys;
   const VkResult en = vkEnumeratePhysicalDevices(instance, &n, &phys);
   if (en != VK_SUCCESS && en != VK_INCOMPLETE) return 1;
   vkGetPhysicalDeviceMemoryProperties(phys, &mp);
   const VkPhysicalDeviceFeatures f = {.sampleRateShading = true};
   const float prio = 1;
   const VkDeviceQueueCreateInfo qi = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1,
                                       .pQueuePriorities = &prio};
   const VkDeviceCreateInfo di = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1,
                                  .pQueueCreateInfos = &qi, .pEnabledFeatures = &f};
   CHECK(vkCreateDevice(phys, &di, NULL, &dev));
#define F(f) f = (PFN_##f)vkGetDeviceProcAddr(dev, #f); if (!f) { fprintf(stderr, "%s missing\n", #f); return 1; }
   FUNCS(F)
#undef F
   VkQueue queue;
   vkGetDeviceQueue(dev, 0, 0, &queue);

   const VkFormat format = VK_FORMAT_R32G32B32A32_UINT;
   uint32_t *data;
   const VkDeviceSize size = W * W * 8 * 16;
   VkBuffer buf = buffer(size, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, (void **)&data);
   const VkSamplerCreateInfo sci = {.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
   VkSampler sampler;
   CHECK(vkCreateSampler(dev, &sci, NULL, &sampler));
   const VkDescriptorSetLayoutBinding bindings[] = {
      {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL},
      {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL}};
   const VkDescriptorSetLayoutCreateInfo li = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
                                               .bindingCount = 2, .pBindings = bindings};
   VkDescriptorSetLayout sl;
   CHECK(vkCreateDescriptorSetLayout(dev, &li, NULL, &sl));
   const VkDescriptorPoolSize ps[] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 8},
                                      {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 8}};
   const VkDescriptorPoolCreateInfo dpi = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 8,
                                           .poolSizeCount = 2, .pPoolSizes = ps};
   VkDescriptorPool dp;
   CHECK(vkCreateDescriptorPool(dev, &dpi, NULL, &dp));
   const VkPushConstantRange pc = {VK_SHADER_STAGE_COMPUTE_BIT, 0, 4};
   const VkPipelineLayoutCreateInfo pli = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1,
                                           .pSetLayouts = &sl, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc};
   VkPipelineLayout layout;
   CHECK(vkCreatePipelineLayout(dev, &pli, NULL, &layout));
   const VkComputePipelineCreateInfo cpi = {.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .layout = layout,
      .stage = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT,
                .module = module(&(struct code){cs_spv, sizeof(cs_spv)}), .pName = "main"}};
   VkPipeline compute;
   CHECK(vkCreateComputePipelines(dev, NULL, 1, &cpi, NULL, &compute));
   const VkCommandPoolCreateInfo cpool = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                                          .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};
   VkCommandPool cp;
   VkCommandBuffer c;
   VkFence fence;
   CHECK(vkCreateCommandPool(dev, &cpool, NULL, &cp));
   const VkCommandBufferAllocateInfo cai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp,
                                            .commandBufferCount = 1};
   CHECK(vkAllocateCommandBuffers(dev, &cai, &c));
   const VkFenceCreateInfo fci = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
   CHECK(vkCreateFence(dev, &fci, NULL, &fence));
   FILE *out = argc > 2 ? fopen(argv[2], "wb") : NULL;
   const struct code fs[] = {{fs0_spv, sizeof(fs0_spv)}, {fs1_spv, sizeof(fs1_spv)}, {fs2_spv, sizeof(fs2_spv)},
                             {fs3_spv, sizeof(fs3_spv)}, {fs4_spv, sizeof(fs4_spv)}, {fs5_spv, sizeof(fs5_spv)}};
   uint32_t bad = 0, cases = 0;

   for (uint32_t samples = 1; samples <= 8; samples *= 2) {
      VkImageFormatProperties ip;
      const VkImageUsageFlags usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
      if (vkGetPhysicalDeviceImageFormatProperties(phys, format, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL, usage, 0,
                                                   &ip) != VK_SUCCESS || !(ip.sampleCounts & samples)) {
         printf("%u samples: not there\n", samples);
         continue;
      }
      VkImage image;
      VkImageView view;
      VkFramebuffer fb;
      VkRenderPass rp;
      VkMemoryRequirements req;
      VkDeviceMemory mem;
      const VkImageCreateInfo ii = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D,
         .format = format, .extent = {W, W, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = samples, .usage = usage};
      CHECK(vkCreateImage(dev, &ii, NULL, &image));
      vkGetImageMemoryRequirements(dev, image, &req);
      const VkMemoryAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size,
                                       .memoryTypeIndex = memory_type(req.memoryTypeBits, 0)};
      CHECK(vkAllocateMemory(dev, &ai, NULL, &mem));
      CHECK(vkBindImageMemory(dev, image, mem, 0));
      const VkImageViewCreateInfo ivi = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = image,
         .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = format, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
      CHECK(vkCreateImageView(dev, &ivi, NULL, &view));
      const VkAttachmentDescription att = {.format = format, .samples = samples, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
         .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
      const VkAttachmentReference ref = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
      const VkSubpassDescription sub = {.colorAttachmentCount = 1, .pColorAttachments = &ref};
      const VkSubpassDependency dep = {0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, 0};
      const VkRenderPassCreateInfo rpi = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, .attachmentCount = 1,
         .pAttachments = &att, .subpassCount = 1, .pSubpasses = &sub, .dependencyCount = 1, .pDependencies = &dep};
      CHECK(vkCreateRenderPass(dev, &rpi, NULL, &rp));
      const VkFramebufferCreateInfo fi = {.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = rp,
         .attachmentCount = 1, .pAttachments = &view, .width = W, .height = W, .layers = 1};
      CHECK(vkCreateFramebuffer(dev, &fi, NULL, &fb));
      const VkDescriptorSetAllocateInfo dsi = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
                                               .descriptorPool = dp, .descriptorSetCount = 1, .pSetLayouts = &sl};
      VkDescriptorSet set;
      CHECK(vkAllocateDescriptorSets(dev, &dsi, &set));
      const VkDescriptorImageInfo img = {sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
      const VkDescriptorBufferInfo bin = {buf, 0, VK_WHOLE_SIZE};
      const VkWriteDescriptorSet writes[] = {
         {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .dstBinding = 0, .descriptorCount = 1,
          .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &img},
         {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .dstBinding = 1, .descriptorCount = 1,
          .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &bin}};
      vkUpdateDescriptorSets(dev, 2, writes, 0, NULL);

      for (uint32_t shader = 0; shader < 6; shader++) {
         const VkPipelineShaderStageCreateInfo stages[] = {
            {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT,
             .module = module(&(struct code){vs_spv, sizeof(vs_spv)}), .pName = "main"},
            {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
             .module = module(&fs[shader]), .pName = "main"}};
         const VkPipelineVertexInputStateCreateInfo vi = {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
         const VkPipelineInputAssemblyStateCreateInfo ia = {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
            .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
         const VkViewport viewport = {0, 0, W, W, 0, 1};
         const VkRect2D scissor = {{0, 0}, {W, W}};
         const VkPipelineViewportStateCreateInfo vp = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
            .viewportCount = 1, .pViewports = &viewport, .scissorCount = 1, .pScissors = &scissor};
         const VkPipelineRasterizationStateCreateInfo rs = {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1};
         const VkPipelineMultisampleStateCreateInfo ms = {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = samples,
            .sampleShadingEnable = shader == 2, .minSampleShading = 1};
         const VkPipelineColorBlendAttachmentState ba = {.colorWriteMask = 15};
         const VkPipelineColorBlendStateCreateInfo cb = {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &ba};
         const VkGraphicsPipelineCreateInfo gpi = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
            .stageCount = 2, .pStages = stages, .pVertexInputState = &vi, .pInputAssemblyState = &ia,
            .pViewportState = &vp, .pRasterizationState = &rs, .pMultisampleState = &ms, .pColorBlendState = &cb,
            .layout = layout, .renderPass = rp};
         VkPipeline pipeline;
         CHECK(vkCreateGraphicsPipelines(dev, NULL, 1, &gpi, NULL, &pipeline));

         memset(data, 0xcd, size);
         const VkCommandBufferBeginInfo bi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
         const VkClearValue clear = {.color.uint32 = {99, 99, 99, 99}};
         const VkRenderPassBeginInfo ri = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = rp,
            .framebuffer = fb, .renderArea = {{0, 0}, {W, W}}, .clearValueCount = 1, .pClearValues = &clear};
         CHECK(vkBeginCommandBuffer(c, &bi));
         vkCmdBeginRenderPass(c, &ri, VK_SUBPASS_CONTENTS_INLINE);
         vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
         vkCmdDraw(c, 3, 1, 0, shader >= 4);
         vkCmdEndRenderPass(c);
         vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_COMPUTE, compute);
         vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &set, 0, NULL);
         vkCmdPushConstants(c, layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, 4, &samples);
         vkCmdDispatch(c, W / 8, W / 8, 1);
         const VkMemoryBarrier host = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
            .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
         vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &host, 0,
                              NULL, 0, NULL);
         CHECK(vkEndCommandBuffer(c));
         const VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &c};
         CHECK(vkQueueSubmit(queue, 1, &si, fence));
         CHECK(vkWaitForFences(dev, 1, &fence, true, 5000000000ull));
         CHECK(vkResetFences(dev, 1, &fence));

         /* Standard positions, in sixteenths, x | y << 8 */
         static const uint32_t where[4][8] = {{0x808}, {0xc0c, 0x404}, {0x206, 0x60e, 0xa02, 0xe0a},
            {0x509, 0xb07, 0x90d, 0x305, 0xd03, 0x701, 0xf0b, 0x10f}};
         uint32_t wrong = 0, seen = 0, centre = 0, full = 0;
         for (uint32_t i = 0; i < W * W * samples; i++) {
            const uint32_t s = i % samples, p = where[__builtin_ctz(samples)][s], *v = data + i * 4;
            if (shader >= 4) { /* only part of the image is drawn */
               if (v[0] == 99)
                  continue;
               seen++;
            }
            if (shader == 5) {
               wrong += v[0] != 116 || v[1] != 100 || v[2] != 100 || v[3] != 116;
               continue;
            }
            if (shader == 4) { /* at a covered sample, or the centre of a pixel covered as a whole */
               const bool whole = v[1] == (1u << samples) - 1;
               bool there = v[2] == i / samples % W && v[3] == i / samples / W, at = whole && v[0] == 0x808;
               full += whole;
               centre += at;
               for (uint32_t j = 0; j < samples; j++)
                  at |= (v[1] >> j & 1) && v[0] == where[__builtin_ctz(samples)][j];
               wrong += !at || !there;
               continue;
            }
            uint32_t loop = 7;
            for (uint32_t j = 0; j < s; j++)
               loop = loop * 5 + j;
            const uint32_t want[4][4] = {{s, 1u << s, p, p}, {p, 1, 2, 3}, {1u << s, p, p, 0}, {loop, s == 2, 0, 0}};
            wrong += memcmp(v, want[shader], 16) != 0;
         }
         printf("%s %u samples fs%u: %u wrong;", wrong ? "BAD" : "ok ", samples, shader, wrong);
         for (uint32_t s = 0; s < samples; s++)
            printf(" [%x %x %x %x]", data[s * 4], data[s * 4 + 1], data[s * 4 + 2], data[s * 4 + 3]);
         if (shader >= 4)
            printf(" of %u, whole %u, at the centre %u", seen, full, centre);
         printf("\n");
         cases++;
         bad += wrong != 0;
         if (out)
            fwrite(data, W * W * samples * 16, 1, out);
      }
   }
   if (out)
      fclose(out);
   printf("SID_RESULT bad=%u/%u\n", bad, cases);
   return bad != 0;
}
