/* Occlusion queries: counts and availability, with render passes that can share a fragment job
 * (PANVK_G2_PASS_MERGE) and queries made available late (PANVK_G2_OQ_LAZY). Every pass loads and
 * stores the same target; scissored full-screen triangles give known counts.
 *
 * Cases (N passes each):
 *   pass     a query inside each pass
 *   upd      the same, a buffer update and its barrier between the passes
 *   two      two queries and one without a draw in each pass
 *   span     queries begun before a pass and ended after the next one, over two passes
 *   split    a shader store in the middle of each query (ends a shared job there)
 *   cover    each queried draw is drawn over, in its pass and by the next one
 *   reuse    copy, reset and use the same query again in one command buffer
 *   copy     copy the results in the same command buffer
 *   copy2    copy them in a second command buffer of the submission
 *   host     the command buffer waits for an event the host sets once it has the results
 *   many     2500 queries in one pass
 *   sparse   every other query of the pool, one per pass
 *   secondary the draws and their queries are in secondary command buffers
 *   indirect a copied result is the instance count of a draw in the next pass
 *   vertex   it is a vertex attribute there, where any but the right one draws nothing
 *   recopy   vkCmdCopyBuffer reads the copied results
 *   indirect2, vertex2, recopy2: the copy ends its command buffer, the barrier begins the next;
 *            in every other pair of frames that is another submission, too
 *
 * Right after the submission the host reads results without waiting: one that is available must
 * already be right. Odd frames use queries that are not precise: zero or not is compared.
 * PANVK_G2_OQ_LAZY=2 makes queries available before their job as a negative control.
 *
 * usage: vulkan_oq driver.so [frames] ; OQ_ONLY=<case number>, OQ_FAST=1 (no slow shader)
 */
#define _POSIX_C_SOURCE 200809L
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <vulkan/vulkan.h>
#include <hardware/hardware.h>
#include <hardware/hwvulkan.h>
#include "oq_spv.h"

#define W 256
#define H 64
#define N 8
#define QUERIES 4096
#define MANY 2500

#define CHECK(call) do { VkResult r_ = (call); if (r_ != VK_SUCCESS) { \
   fprintf(stderr, "%s:%d: %s: %d\n", __FILE__, __LINE__, #call, r_); exit(1); } } while (0)

#define DEVICE_FUNCS(F) \
   F(vkGetDeviceQueue) F(vkCreateBuffer) F(vkGetBufferMemoryRequirements) F(vkAllocateMemory) \
   F(vkBindBufferMemory) F(vkMapMemory) F(vkCreateImage) F(vkGetImageMemoryRequirements) \
   F(vkBindImageMemory) F(vkCreateImageView) F(vkCreateRenderPass) F(vkCreateFramebuffer) \
   F(vkCreateShaderModule) F(vkCreateDescriptorSetLayout) F(vkCreatePipelineLayout) \
   F(vkCreateDescriptorPool) F(vkAllocateDescriptorSets) F(vkUpdateDescriptorSets) \
   F(vkCreateGraphicsPipelines) F(vkCreateCommandPool) F(vkAllocateCommandBuffers) \
   F(vkBeginCommandBuffer) F(vkEndCommandBuffer) F(vkCmdPipelineBarrier) F(vkCmdBeginRenderPass) \
   F(vkCmdEndRenderPass) F(vkCmdBindPipeline) F(vkCmdBindDescriptorSets) F(vkCmdSetViewport) \
   F(vkCmdSetScissor) F(vkCmdDraw) F(vkCmdDrawIndirect) F(vkCmdBindVertexBuffers) F(vkCmdCopyBuffer) F(vkCmdFillBuffer) F(vkCmdExecuteCommands) \
   F(vkCreateQueryPool) F(vkCmdResetQueryPool) F(vkCmdBeginQuery) F(vkCmdEndQuery) \
   F(vkCmdCopyQueryPoolResults) F(vkGetQueryPoolResults) F(vkCreateEvent) F(vkSetEvent) \
   F(vkResetEvent) F(vkCmdWaitEvents) F(vkCreateFence) F(vkWaitForFences) F(vkResetFences) \
   F(vkQueueSubmit) F(vkDeviceWaitIdle) F(vkResetCommandPool)

#define F(n) static PFN_##n n;
DEVICE_FUNCS(F)
#undef F

static VkDevice device;
static VkPhysicalDeviceMemoryProperties mp;
static VkRenderPass render_pass;
static VkFramebuffer fb;
static VkPipelineLayout layout;
static VkDescriptorSet set;
static VkQueryPool pool;
static VkPipeline plain, slow, store, vertex;
static VkQueryControlFlags precise;

enum { C_PASS, C_UPD, C_TWO, C_SPAN, C_SPLIT, C_COVER, C_REUSE, C_COPY, C_COPY2, C_HOST, C_MANY, C_SPARSE,
       C_SECONDARY, C_INDIRECT, C_VERTEX, C_RECOPY, C_INDIRECT2, C_VERTEX2, C_RECOPY2, C_COUNT };
static const char *names[] = {"pass", "upd", "two", "span", "split", "cover", "reuse", "copy", "copy2", "host",
                              "many", "sparse", "secondary", "indirect", "vertex", "recopy", "indirect2", "vertex2", "recopy2"};

/* expected counts: of the queries, and of what is copied */
static int64_t want[QUERIES], want_copy[QUERIES];

static uint32_t
memory_type(uint32_t bits, VkMemoryPropertyFlags props)
{
   for (uint32_t t = 0; t < mp.memoryTypeCount; t++)
      if ((bits & (1u << t)) && (mp.memoryTypes[t].propertyFlags & props) == props)
         return t;
   return 0;
}

static VkBuffer
buffer(VkDeviceSize size, void **map)
{
   VkBufferCreateInfo bci = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size,
      .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
               VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
               VK_BUFFER_USAGE_TRANSFER_SRC_BIT};
   VkBuffer b;
   VkDeviceMemory m;
   VkMemoryRequirements mr;
   CHECK(vkCreateBuffer(device, &bci, NULL, &b));
   vkGetBufferMemoryRequirements(device, b, &mr);
   VkMemoryAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size,
      .memoryTypeIndex = memory_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
   CHECK(vkAllocateMemory(device, &ai, NULL, &m));
   CHECK(vkBindBufferMemory(device, b, m, 0));
   CHECK(vkMapMemory(device, m, 0, size, 0, map));
   return b;
}

static VkShaderModule
module(const uint32_t *code, size_t size)
{
   VkShaderModuleCreateInfo smi = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = size,
      .pCode = code};
   VkShaderModule m;
   CHECK(vkCreateShaderModule(device, &smi, NULL, &m));
   return m;
}

static VkPipeline
graphics(VkShaderModule vs, VkShaderModule fs, int vb)
{
   VkPipelineShaderStageCreateInfo stages[2] = {
      {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT,
       .module = vs, .pName = "main"},
      {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
       .module = fs, .pName = "main"}};
   VkVertexInputBindingDescription vbd = {0, 4, VK_VERTEX_INPUT_RATE_INSTANCE};
   VkVertexInputAttributeDescription vad = {0, 0, VK_FORMAT_R32_UINT, 0};
   VkPipelineVertexInputStateCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
      .vertexBindingDescriptionCount = vb, .pVertexBindingDescriptions = &vbd,
      .vertexAttributeDescriptionCount = vb, .pVertexAttributeDescriptions = &vad};
   VkPipelineInputAssemblyStateCreateInfo ia = {.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
      .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
   VkPipelineViewportStateCreateInfo vp = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
      .viewportCount = 1, .scissorCount = 1};
   VkPipelineRasterizationStateCreateInfo rs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
      .polygonMode = VK_POLYGON_MODE_FILL, .lineWidth = 1.0f};
   VkPipelineMultisampleStateCreateInfo ms = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
      .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
   VkPipelineColorBlendAttachmentState ba = {.colorWriteMask = 0xf};
   VkPipelineColorBlendStateCreateInfo cb = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
      .attachmentCount = 1, .pAttachments = &ba};
   VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
   VkPipelineDynamicStateCreateInfo ds = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
      .dynamicStateCount = 2, .pDynamicStates = dyn};
   VkGraphicsPipelineCreateInfo gpi = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
      .stageCount = 2, .pStages = stages, .pVertexInputState = &vi, .pInputAssemblyState = &ia,
      .pViewportState = &vp, .pRasterizationState = &rs, .pMultisampleState = &ms, .pColorBlendState = &cb,
      .pDynamicState = &ds, .layout = layout, .renderPass = render_pass};
   VkPipeline p;
   CHECK(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &gpi, NULL, &p));
   return p;
}

static void
state(VkCommandBuffer cmd)
{
   VkViewport vp = {0, 0, W, H, 0, 1};
   vkCmdSetViewport(cmd, 0, 1, &vp);
   vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, NULL);
}

static void
begin_pass(VkCommandBuffer cmd, VkSubpassContents contents)
{
   VkRenderPassBeginInfo rbi = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = render_pass,
      .framebuffer = fb, .renderArea = {{0, 0}, {W, H}}};
   vkCmdBeginRenderPass(cmd, &rbi, contents);
   if (contents == VK_SUBPASS_CONTENTS_INLINE)
      state(cmd);
}

/* Draws w x h pixels, returns how many that is. */
static int64_t
draw(VkCommandBuffer cmd, VkPipeline p, uint32_t w, uint32_t h)
{
   VkRect2D sc = {{3, 5}, {w, h}};
   vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
   vkCmdSetScissor(cmd, 0, 1, &sc);
   vkCmdDraw(cmd, 3, 1, 0, 0);
   return (int64_t)w * h;
}

static void
barrier(VkCommandBuffer cmd, VkPipelineStageFlags src, VkAccessFlags sa, VkPipelineStageFlags dst, VkAccessFlags da)
{
   VkMemoryBarrier b = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = sa, .dstAccessMask = da};
   vkCmdPipelineBarrier(cmd, src, dst, 0, 1, &b, 0, NULL, 0, NULL);
}

static double
now(void)
{
   struct timespec t;
   clock_gettime(CLOCK_MONOTONIC, &t);
   return t.tv_sec + t.tv_nsec * 1e-9;
}

static int
right(int64_t got, int64_t expect)
{
   return precise ? got == expect : !got == !expect;
}

int
main(int argc, char **argv)
{
   setbuf(stdout, NULL);
   if (argc < 2) {
      fprintf(stderr, "usage: %s driver.so [frames]\n", argv[0]);
      return 2;
   }
   const uint32_t frames = argc > 2 ? strtoul(argv[2], NULL, 10) : 20;
   const char *only_env = getenv("OQ_ONLY"), *fast_env = getenv("OQ_FAST");
   const int only = only_env ? atoi(only_env) : -1;

   void *library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
   if (!library) { fprintf(stderr, "%s\n", dlerror()); return 1; }
   PFN_vkGetInstanceProcAddr get = (PFN_vkGetInstanceProcAddr)dlsym(library, "vk_icdGetInstanceProcAddr");
   PFN_vkCreateInstance create = NULL;
   if (!get) {
      hwvulkan_device_t *hal = NULL;
      hwvulkan_module_t *mod = dlsym(library, HAL_MODULE_INFO_SYM_AS_STR);
      if (!mod || mod->common.methods->open(&mod->common, HWVULKAN_DEVICE_0, (hw_device_t **)&hal))
         return 1;
      get = hal->GetInstanceProcAddr;
      create = hal->CreateInstance;
   }
   if (!create)
      create = (PFN_vkCreateInstance)get(NULL, "vkCreateInstance");
   VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "g2_oq",
      .apiVersion = VK_API_VERSION_1_2};
   VkInstanceCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
   VkInstance instance;
   CHECK(create(&ici, NULL, &instance));
#define I(n) PFN_##n n = (PFN_##n)get(instance, #n)
   I(vkEnumeratePhysicalDevices); I(vkGetPhysicalDeviceMemoryProperties); I(vkCreateDevice); I(vkGetDeviceProcAddr);
   uint32_t n = 1;
   VkPhysicalDevice physical;
   VkResult en = vkEnumeratePhysicalDevices(instance, &n, &physical);
   if (en != VK_SUCCESS && en != VK_INCOMPLETE) return 1;
   vkGetPhysicalDeviceMemoryProperties(physical, &mp);
   VkPhysicalDeviceFeatures feat = {.occlusionQueryPrecise = VK_TRUE, .inheritedQueries = VK_TRUE,
      .fragmentStoresAndAtomics = VK_TRUE};
   float prio = 1.0f;
   VkDeviceQueueCreateInfo qi = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1,
      .pQueuePriorities = &prio};
   VkDeviceCreateInfo di = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1,
      .pQueueCreateInfos = &qi, .pEnabledFeatures = &feat};
   VkResult cr = vkCreateDevice(physical, &di, NULL, &device);
   if (cr == VK_ERROR_FEATURE_NOT_PRESENT) {
      feat.inheritedQueries = VK_FALSE;
      cr = vkCreateDevice(physical, &di, NULL, &device);
   }
   CHECK(cr);
#define F(n) n = (PFN_##n)vkGetDeviceProcAddr(device, #n); if (!n) { fprintf(stderr, "%s missing\n", #n); return 1; }
   DEVICE_FUNCS(F)
#undef F
   VkQueue queue;
   vkGetDeviceQueue(device, 0, 0, &queue);

   uint32_t *ssbo, *args;
   uint64_t *copied;
   VkBuffer ab = buffer(QUERIES * 16, (void **)&args);
   VkBuffer sb = buffer(4096, (void **)&ssbo), cb = buffer(QUERIES * 16, (void **)&copied);

   VkAttachmentDescription att = {.format = VK_FORMAT_R32_UINT, .samples = VK_SAMPLE_COUNT_1_BIT,
      .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD, .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
      .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE, .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
      .initialLayout = VK_IMAGE_LAYOUT_GENERAL, .finalLayout = VK_IMAGE_LAYOUT_GENERAL};
   VkAttachmentReference ref = {0, VK_IMAGE_LAYOUT_GENERAL};
   VkSubpassDescription sub = {.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS, .colorAttachmentCount = 1,
      .pColorAttachments = &ref};
   VkRenderPassCreateInfo rpi = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, .attachmentCount = 1,
      .pAttachments = &att, .subpassCount = 1, .pSubpasses = &sub};
   CHECK(vkCreateRenderPass(device, &rpi, NULL, &render_pass));

   VkImageCreateInfo imi = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D,
      .format = VK_FORMAT_R32_UINT, .extent = {W, H, 1}, .mipLevels = 1, .arrayLayers = 1,
      .samples = VK_SAMPLE_COUNT_1_BIT, .tiling = VK_IMAGE_TILING_OPTIMAL,
      .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT};
   VkImage image;
   VkMemoryRequirements mr;
   VkDeviceMemory m;
   VkImageView view;
   CHECK(vkCreateImage(device, &imi, NULL, &image));
   vkGetImageMemoryRequirements(device, image, &mr);
   VkMemoryAllocateInfo mai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size,
      .memoryTypeIndex = memory_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
   CHECK(vkAllocateMemory(device, &mai, NULL, &m));
   CHECK(vkBindImageMemory(device, image, m, 0));
   VkImageViewCreateInfo vci = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = image,
      .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = VK_FORMAT_R32_UINT,
      .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
   CHECK(vkCreateImageView(device, &vci, NULL, &view));
   VkFramebufferCreateInfo fci = {.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = render_pass,
      .attachmentCount = 1, .pAttachments = &view, .width = W, .height = H, .layers = 1};
   CHECK(vkCreateFramebuffer(device, &fci, NULL, &fb));

   VkDescriptorSetLayoutBinding bind = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, NULL};
   VkDescriptorSetLayoutCreateInfo sli = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
      .bindingCount = 1, .pBindings = &bind};
   VkDescriptorSetLayout sl;
   CHECK(vkCreateDescriptorSetLayout(device, &sli, NULL, &sl));
   VkPipelineLayoutCreateInfo pli = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1,
      .pSetLayouts = &sl};
   CHECK(vkCreatePipelineLayout(device, &pli, NULL, &layout));
   VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1};
   VkDescriptorPoolCreateInfo dpi = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 1,
      .poolSizeCount = 1, .pPoolSizes = &ps};
   VkDescriptorPool dp;
   CHECK(vkCreateDescriptorPool(device, &dpi, NULL, &dp));
   VkDescriptorSetAllocateInfo dai = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = dp,
      .descriptorSetCount = 1, .pSetLayouts = &sl};
   CHECK(vkAllocateDescriptorSets(device, &dai, &set));
   VkDescriptorBufferInfo dbi = {sb, 0, VK_WHOLE_SIZE};
   VkWriteDescriptorSet wr = {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .descriptorCount = 1,
      .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &dbi};
   vkUpdateDescriptorSets(device, 1, &wr, 0, NULL);

#define M(n) module(n##_spv, sizeof(n##_spv))
   VkShaderModule vs = M(vs);
   plain = graphics(vs, M(fs), 0);
   vertex = graphics(M(vs_vb), M(fs), 1);
   slow = fast_env && atoi(fast_env) ? plain : graphics(vs, M(fs_slow), 0);
   store = graphics(vs, M(fs_store), 0);

   VkQueryPoolCreateInfo qpi = {.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
      .queryType = VK_QUERY_TYPE_OCCLUSION, .queryCount = QUERIES};
   CHECK(vkCreateQueryPool(device, &qpi, NULL, &pool));
   VkEventCreateInfo evi = {.sType = VK_STRUCTURE_TYPE_EVENT_CREATE_INFO};
   VkEvent event;
   CHECK(vkCreateEvent(device, &evi, NULL, &event));
   VkFenceCreateInfo fei = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
   VkFence fence;
   CHECK(vkCreateFence(device, &fei, NULL, &fence));
   VkCommandPoolCreateInfo cpi = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
   VkCommandPool cp;
   CHECK(vkCreateCommandPool(device, &cpi, NULL, &cp));
   VkCommandBuffer cmds[N + 2], secs[N];
   VkCommandBufferAllocateInfo cai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp,
      .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = N + 2};
   CHECK(vkAllocateCommandBuffers(device, &cai, cmds));
   cai.level = VK_COMMAND_BUFFER_LEVEL_SECONDARY;
   cai.commandBufferCount = N;
   CHECK(vkAllocateCommandBuffers(device, &cai, secs));

   uint32_t total = 0;
   for (int c = 0; c < C_COUNT; c++) {
      uint32_t bad = 0, early = 0, count = 0, ready = 0;
      int64_t sample_got = 0, sample_want = 0;

      if (only >= 0 && c != only)
         continue;
      for (uint32_t f = 0; f < frames; f++) {
         const VkCommandBufferBeginInfo bi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
            .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
         const VkQueryResultFlags cf = VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT |
                                       VK_QUERY_RESULT_WITH_AVAILABILITY_BIT;
         VkCommandBuffer cmd = cmds[1];
         uint32_t q = 0, ncopy = 0;

         precise = f & 1 ? 0 : VK_QUERY_CONTROL_PRECISE_BIT;
         memset(want, 0xff, sizeof(want));
         memset(want_copy, 0xff, sizeof(want_copy));
         memset(copied, 0xee, QUERIES * 16);
         CHECK(vkResetCommandPool(device, cp, 0));

         /* The reset is a submission of its own: the host must not see what the last frame left. */
         CHECK(vkBeginCommandBuffer(cmds[0], &bi));
         vkCmdResetQueryPool(cmds[0], pool, 0, QUERIES);
         CHECK(vkEndCommandBuffer(cmds[0]));
         VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = cmds};
         CHECK(vkQueueSubmit(queue, 1, &si, fence));
         CHECK(vkWaitForFences(device, 1, &fence, VK_TRUE, 10000000000ull));
         CHECK(vkResetFences(device, 1, &fence));

         if (c == C_SECONDARY) {
            VkCommandBufferInheritanceInfo inh = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO,
               .renderPass = render_pass, .framebuffer = fb};
            VkCommandBufferBeginInfo sbi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
               .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT | VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT,
               .pInheritanceInfo = &inh};
            for (uint32_t i = 0; i < N; i++) {
               CHECK(vkBeginCommandBuffer(secs[i], &sbi));
               state(secs[i]);
               vkCmdBeginQuery(secs[i], pool, i, precise);
               want[i] = draw(secs[i], i & 1 ? slow : plain, 11 * i + 9, 13 + i);
               vkCmdEndQuery(secs[i], pool, i);
               CHECK(vkEndCommandBuffer(secs[i]));
            }
         }

         CHECK(vkBeginCommandBuffer(cmd, &bi));
         switch (c) {
         case C_PASS: case C_UPD: case C_COPY: case C_COPY2: case C_HOST: case C_SPARSE: case C_SPLIT: case C_COVER:
            for (uint32_t i = 0; i < (c == C_SPARSE ? 100 : N); i++) {
               q = c == C_SPARSE ? 2 * i : i;
               begin_pass(cmd, VK_SUBPASS_CONTENTS_INLINE);
               if (i & 1)
                  draw(cmd, plain, 7, 7);
               vkCmdBeginQuery(cmd, pool, q, precise);
               want[q] = draw(cmd, i % 3 == 1 && c != C_SPARSE ? slow : plain, 5 * (i % 40) + 1, 2 * (i % 20) + 3);
               if (c == C_SPLIT) {
                  want[q] += draw(cmd, store, 17, i + 1);
                  want[q] += draw(cmd, plain, 200, 31);
               }
               vkCmdEndQuery(cmd, pool, q);
               if (c == C_COVER)
                  draw(cmd, plain, W - 3, H - 5);
               vkCmdEndRenderPass(cmd);
               if (c == C_UPD) {
                  vkCmdFillBuffer(cmd, sb, 256, 256, i);
                  barrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                          VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT);
               }
            }
            if (c == C_COVER) {
               begin_pass(cmd, VK_SUBPASS_CONTENTS_INLINE);
               draw(cmd, plain, W - 3, H - 5);
               vkCmdEndRenderPass(cmd);
            }
            if (c == C_COPY || c == C_COPY2) {
               if (c == C_COPY2) {
                  CHECK(vkEndCommandBuffer(cmd));
                  cmd = cmds[2];
                  CHECK(vkBeginCommandBuffer(cmd, &bi));
               }
               vkCmdCopyQueryPoolResults(cmd, pool, 0, N, cb, 0, 16, cf);
               ncopy = N;
               memcpy(want_copy, want, N * sizeof(want[0]));
            }
            if (c == C_HOST) {
               VkMemoryBarrier b = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_HOST_WRITE_BIT,
                  .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT};
               vkCmdWaitEvents(cmd, 1, &event, VK_PIPELINE_STAGE_HOST_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 1, &b,
                               0, NULL, 0, NULL);
               begin_pass(cmd, VK_SUBPASS_CONTENTS_INLINE);
               draw(cmd, plain, 20, 20);
               vkCmdEndRenderPass(cmd);
            }
            break;
         case C_TWO:
            for (uint32_t i = 0; i < N; i++) {
               begin_pass(cmd, VK_SUBPASS_CONTENTS_INLINE);
               for (uint32_t k = 0; k < 3; k++) {
                  q = 3 * i + k;
                  vkCmdBeginQuery(cmd, pool, q, precise);
                  want[q] = k == 1 ? 0 : draw(cmd, k ? slow : plain, 9 * i + 5, 3 * k + 2);
                  vkCmdEndQuery(cmd, pool, q);
               }
               vkCmdEndRenderPass(cmd);
            }
            break;
         case C_SPAN:
            for (uint32_t i = 0; i < N; i++) {
               vkCmdBeginQuery(cmd, pool, i, precise);
               begin_pass(cmd, VK_SUBPASS_CONTENTS_INLINE);
               want[i] = draw(cmd, slow, 30 + i, 9);
               vkCmdEndRenderPass(cmd);
               begin_pass(cmd, VK_SUBPASS_CONTENTS_INLINE);
               want[i] += draw(cmd, slow, 77, 2 * i + 1);
               vkCmdEndRenderPass(cmd);
               vkCmdEndQuery(cmd, pool, i);
            }
            break;
         case C_REUSE:
            for (uint32_t i = 0; i < N; i++) {
               begin_pass(cmd, VK_SUBPASS_CONTENTS_INLINE);
               vkCmdBeginQuery(cmd, pool, 5, precise);
               want[5] = want_copy[i] = draw(cmd, slow, 100 + i, 4 * i + 1);
               vkCmdEndQuery(cmd, pool, 5);
               vkCmdEndRenderPass(cmd);
               vkCmdCopyQueryPoolResults(cmd, pool, 5, 1, cb, 16 * i, 16, cf);
               if (i + 1 < N)
                  vkCmdResetQueryPool(cmd, pool, 5, 1);
            }
            ncopy = N;
            break;
         case C_MANY:
            begin_pass(cmd, VK_SUBPASS_CONTENTS_INLINE);
            for (uint32_t i = 0; i < MANY; i++) {
               vkCmdBeginQuery(cmd, pool, i, precise);
               want[i] = draw(cmd, plain, i % 97 + 1, i % 13 + 1);
               vkCmdEndQuery(cmd, pool, i);
            }
            vkCmdEndRenderPass(cmd);
            break;
         case C_INDIRECT: case C_VERTEX: case C_RECOPY: case C_INDIRECT2: case C_VERTEX2: case C_RECOPY2:
            for (uint32_t i = 0; i < N; i++) {
               const VkBufferCopy copy = {32 * i, 16 * i, 16};
               const VkDeviceSize at = 32 * i;

               /* one draw command each, its instance count in the way of the 32 bit result */
               memcpy(&args[8 * i], (uint32_t[8]){3, 0, 0, 0}, 32);
               begin_pass(cmd, VK_SUBPASS_CONTENTS_INLINE);
               draw(cmd, slow, W - 3, H - 5);
               vkCmdBeginQuery(cmd, pool, 2 * i, VK_QUERY_CONTROL_PRECISE_BIT);
               want[2 * i] = draw(cmd, plain, 1, 1);
               vkCmdEndQuery(cmd, pool, 2 * i);
               vkCmdEndRenderPass(cmd);
               if (c == C_RECOPY || c == C_RECOPY2) {
                  vkCmdCopyQueryPoolResults(cmd, pool, 2 * i, 1, ab, 32 * i, 16, cf);
                  if (c == C_RECOPY2) {
                     CHECK(vkEndCommandBuffer(cmd));
                     cmd = cmds[2 + i];
                     CHECK(vkBeginCommandBuffer(cmd, &bi));
                  }
                  barrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                          VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
                  vkCmdCopyBuffer(cmd, ab, cb, 1, &copy);
                  want_copy[i] = 1;
                  ncopy = N;
                  continue;
               }
               vkCmdCopyQueryPoolResults(cmd, pool, 2 * i, 1, ab, 32 * i + 4, 16, VK_QUERY_RESULT_WAIT_BIT);
               if (c > C_RECOPY) {
                  CHECK(vkEndCommandBuffer(cmd));
                  cmd = cmds[2 + i];
                  CHECK(vkBeginCommandBuffer(cmd, &bi));
               }
               barrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                       VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                       VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT);
               begin_pass(cmd, VK_SUBPASS_CONTENTS_INLINE);
               vkCmdBeginQuery(cmd, pool, 2 * i + 1, precise);
               if (c == C_INDIRECT || c == C_INDIRECT2) {
                  VkRect2D sc = {{3, 5}, {20 + i, 9}};
                  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, plain);
                  vkCmdSetScissor(cmd, 0, 1, &sc);
                  vkCmdDrawIndirect(cmd, ab, at, 1, 16);
                  want[2 * i + 1] = (20 + i) * 9;
               } else {
                  const VkDeviceSize va = at + 4;
                  vkCmdBindVertexBuffers(cmd, 0, 1, &ab, &va);
                  want[2 * i + 1] = draw(cmd, vertex, 20 + i, 9);
               }
               vkCmdEndQuery(cmd, pool, 2 * i + 1);
               vkCmdEndRenderPass(cmd);
            }
            break;
         case C_SECONDARY:
            for (uint32_t i = 0; i < N; i++) {
               begin_pass(cmd, VK_SUBPASS_CONTENTS_SECONDARY_COMMAND_BUFFERS);
               vkCmdExecuteCommands(cmd, 1, &secs[i]);
               vkCmdEndRenderPass(cmd);
            }
            break;
         }
         if (ncopy)
            barrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                    VK_ACCESS_HOST_READ_BIT);
         CHECK(vkEndCommandBuffer(cmd));
         si.pCommandBuffers = &cmds[1];
         si.commandBufferCount = c > C_RECOPY ? N + 1 : c == C_COPY2 ? 2 : 1;
         if (c > C_RECOPY && (f & 2)) {
            si.commandBufferCount = 1;
            for (uint32_t i = 0; i < N; i++, si.pCommandBuffers++)
               CHECK(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
         }
         CHECK(vkQueueSubmit(queue, 1, &si, fence));

         /* Without waiting: what is available is right. The last result of reuse comes and goes. */
         const double t0 = now();
         static uint8_t seen[QUERIES];
         memset(seen, 0, sizeof(seen));
         for (uint32_t left = 1; left && c != C_REUSE && now() - t0 < 3.0;) {
            left = 0;
            for (uint32_t i = 0; i < QUERIES; i++) {
               uint64_t r[2] = {0, 0};
               if (want[i] < 0 || seen[i])
                  continue;
               vkGetQueryPoolResults(device, pool, i, 1, sizeof(r), r, 16,
                                     VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
               if (!r[1]) {
                  left++;
                  continue;
               }
               seen[i] = 1;
               ready++;
               if (!right(r[0], want[i])) {
                  early++;
                  sample_got = r[0];
                  sample_want = want[i];
               }
            }
         }
         if (c == C_HOST)
            CHECK(vkSetEvent(device, event));
         CHECK(vkWaitForFences(device, 1, &fence, VK_TRUE, 10000000000ull));
         CHECK(vkResetFences(device, 1, &fence));
         if (c == C_HOST)
            CHECK(vkResetEvent(device, event));

         for (uint32_t i = 0; i < QUERIES; i++) {
            uint64_t r[2] = {0, 0};
            if (want[i] >= 0) {
               vkGetQueryPoolResults(device, pool, i, 1, sizeof(r), r, 16,
                                     VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
               count++;
               /* All of them became available without the host waiting for the submission. */
               if (!r[1] || !right(r[0], want[i]) || (c != C_REUSE && !seen[i])) {
                  bad++;
                  sample_got = r[1] ? (int64_t)r[0] : -1;
                  sample_want = want[i];
               }
            }
            if (i < ncopy) {
               count++;
               if (!copied[2 * i + 1] || !right(copied[2 * i], want_copy[i])) {
                  bad++;
                  sample_got = copied[2 * i];
                  sample_want = want_copy[i];
               }
            }
         }
      }
      total += bad + early;
      printf("%2d %-9s bad=%u/%u early=%u/%u%s", c, names[c], bad, count, early, ready, bad + early ? "" : "\n");
      if (bad + early)
         printf(" e.g. %lld for %lld\n", (long long)sample_got, (long long)sample_want);
   }
   printf("RESULT bad=%u\n", total);
   vkDeviceWaitIdle(device);
   return total != 0;
}
