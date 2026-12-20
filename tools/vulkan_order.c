/* Two checks of rules the driver once broke (docs/AUDIT-2026-12-10.md).
 *
 * order: a submission without command buffers signals its fence only when everything submitted to the queue before it
 *   has finished, not just the semaphores it waits for.
 *     idle     the semaphore is already signaled, a long dispatch is pending
 *     pending  the semaphore belongs to a pending dispatch, a second one was submitted after it
 *     covered  the semaphore belongs to the last dispatch (what a present does): nothing extra to wait for; the time
 *              vkQueueSubmit takes is printed
 *   Each counts the rounds in which the fence signaled before the dispatch had written its result.
 * view: two layers drawn at once (viewMask 3); the vertex shader writes gl_ViewIndex, the fragment shader too.
 *   Counts the wrong texels of each.
 * lost (not part of all): a queue group the kernel ended must not leave its sync files pending, they hold up the
 *   compositor and end in a GPU reset. Run with PANVK_G2_DIAGNOSTICS=1 KBASE_CSF_TEST_LOST=20: the driver keeps the 20th
 *   submission from the GPU and acts as if an error had been reported 200 ms later, nothing goes wrong on the GPU.
 *   KBASE_CSF_TEST_LOST=-20 shows the old behaviour (the first few submissions are the driver's own). Waits at most 3 s, well below the kernel's 10 s limit.
 *
 * usage: vulkan_order driver.so [order|view|all|lost [rounds]]
 * Build: tools/order-build.sh */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
#include <dlfcn.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "work/order_spv.h"

#define CHECK(call) do { VkResult r_ = (call); if (r_ != VK_SUCCESS) { \
   fprintf(stderr, "%s failed: %d\n", #call, r_); return 1; } } while (0)
#define LOAD(name) PFN_##name name = (PFN_##name)get(instance, #name); \
   if (!name) { fprintf(stderr, "%s missing\n", #name); return 1; }
#define T(x) .sType = VK_STRUCTURE_TYPE_##x

static PFN_vkGetInstanceProcAddr get;
static VkInstance instance;
static VkPhysicalDevice physical;
static VkDevice device;
static VkQueue queue;
static uint32_t family;
static VkPhysicalDeviceMemoryProperties mp;

static double
now_us(void)
{
   struct timespec ts;
   clock_gettime(CLOCK_MONOTONIC, &ts);
   return ts.tv_sec * 1e6 + ts.tv_nsec / 1e3;
}

static uint32_t
memory_type(uint32_t bits, VkMemoryPropertyFlags want)
{
   uint32_t t = 0;
   while (t < mp.memoryTypeCount && (!(bits & (1u << t)) || (mp.memoryTypes[t].propertyFlags & want) != want))
      t++;
   return t;
}

static int
make_buffer(VkDeviceSize size, VkBuffer *buffer, void **map)
{
   LOAD(vkCreateBuffer); LOAD(vkGetBufferMemoryRequirements); LOAD(vkAllocateMemory); LOAD(vkBindBufferMemory);
   LOAD(vkMapMemory);
   VkBufferCreateInfo bci = {T(BUFFER_CREATE_INFO), .size = size,
      .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT};
   CHECK(vkCreateBuffer(device, &bci, NULL, buffer));
   VkMemoryRequirements req;
   vkGetBufferMemoryRequirements(device, *buffer, &req);
   VkMemoryAllocateInfo mai = {T(MEMORY_ALLOCATE_INFO), .allocationSize = req.size,
      .memoryTypeIndex = memory_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
   VkDeviceMemory memory;
   CHECK(vkAllocateMemory(device, &mai, NULL, &memory));
   CHECK(vkBindBufferMemory(device, *buffer, memory, 0));
   CHECK(vkMapMemory(device, memory, 0, VK_WHOLE_SIZE, 0, map));
   return 0;
}

static int
cmp_double(const void *a, const void *b)
{
   const double x = *(const double *)a, y = *(const double *)b;
   return (x > y) - (x < y);
}

static int
order_test(unsigned rounds, unsigned *early)
{
   LOAD(vkCreateShaderModule); LOAD(vkCreateDescriptorSetLayout); LOAD(vkCreatePipelineLayout);
   LOAD(vkCreateComputePipelines); LOAD(vkCreateDescriptorPool); LOAD(vkAllocateDescriptorSets);
   LOAD(vkUpdateDescriptorSets); LOAD(vkCreateCommandPool); LOAD(vkAllocateCommandBuffers);
   LOAD(vkBeginCommandBuffer); LOAD(vkEndCommandBuffer); LOAD(vkCmdBindPipeline); LOAD(vkCmdBindDescriptorSets);
   LOAD(vkCmdPushConstants); LOAD(vkCmdDispatch); LOAD(vkCmdPipelineBarrier); LOAD(vkCreateSemaphore);
   LOAD(vkCreateFence); LOAD(vkResetFences); LOAD(vkWaitForFences); LOAD(vkQueueSubmit); LOAD(vkQueueWaitIdle);

   /* one 4-byte result per command buffer, 256 bytes apart */
   VkBuffer buffer;
   volatile uint32_t *map;
   if (make_buffer(4096, &buffer, (void **)&map)) return 1;
   VkShaderModuleCreateInfo smi = {T(SHADER_MODULE_CREATE_INFO), .codeSize = sizeof(order_delay_spv), .pCode = order_delay_spv};
   VkShaderModule module;
   CHECK(vkCreateShaderModule(device, &smi, NULL, &module));
   VkDescriptorSetLayoutBinding bind = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL};
   VkDescriptorSetLayoutCreateInfo sli = {T(DESCRIPTOR_SET_LAYOUT_CREATE_INFO), .bindingCount = 1, .pBindings = &bind};
   VkDescriptorSetLayout set_layout;
   CHECK(vkCreateDescriptorSetLayout(device, &sli, NULL, &set_layout));
   VkPushConstantRange push = {VK_SHADER_STAGE_COMPUTE_BIT, 0, 4};
   VkPipelineLayoutCreateInfo pli = {T(PIPELINE_LAYOUT_CREATE_INFO), .setLayoutCount = 1, .pSetLayouts = &set_layout,
      .pushConstantRangeCount = 1, .pPushConstantRanges = &push};
   VkPipelineLayout layout;
   CHECK(vkCreatePipelineLayout(device, &pli, NULL, &layout));
   VkComputePipelineCreateInfo cpi = {T(COMPUTE_PIPELINE_CREATE_INFO), .layout = layout,
      .stage = {T(PIPELINE_SHADER_STAGE_CREATE_INFO), .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = module, .pName = "main"}};
   VkPipeline pipeline;
   CHECK(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &cpi, NULL, &pipeline));
   VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2};
   VkDescriptorPoolCreateInfo dpi = {T(DESCRIPTOR_POOL_CREATE_INFO), .maxSets = 2, .poolSizeCount = 1, .pPoolSizes = &ps};
   VkDescriptorPool dpool;
   CHECK(vkCreateDescriptorPool(device, &dpi, NULL, &dpool));
   VkDescriptorSet sets[2];
   VkCommandPoolCreateInfo pci = {T(COMMAND_POOL_CREATE_INFO), .queueFamilyIndex = family};
   VkCommandPool pool;
   CHECK(vkCreateCommandPool(device, &pci, NULL, &pool));
   VkCommandBufferAllocateInfo cai = {T(COMMAND_BUFFER_ALLOCATE_INFO), .commandPool = pool, .commandBufferCount = 2};
   VkCommandBuffer cmds[2];
   CHECK(vkAllocateCommandBuffers(device, &cai, cmds));
   const uint32_t iterations[2] = {2000000, 3000000};
   uint32_t expected[2];
   for (int c = 0; c < 2; c++) {
      VkDescriptorSetAllocateInfo dsi = {T(DESCRIPTOR_SET_ALLOCATE_INFO), .descriptorPool = dpool, .descriptorSetCount = 1, .pSetLayouts = &set_layout};
      CHECK(vkAllocateDescriptorSets(device, &dsi, &sets[c]));
      VkDescriptorBufferInfo dbi = {buffer, 256 * c, 4};
      VkWriteDescriptorSet write = {T(WRITE_DESCRIPTOR_SET), .dstSet = sets[c], .descriptorCount = 1,
         .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &dbi};
      vkUpdateDescriptorSets(device, 1, &write, 0, NULL);
      VkCommandBufferBeginInfo begin = {T(COMMAND_BUFFER_BEGIN_INFO)};
      CHECK(vkBeginCommandBuffer(cmds[c], &begin));
      vkCmdBindPipeline(cmds[c], VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
      vkCmdBindDescriptorSets(cmds[c], VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &sets[c], 0, NULL);
      vkCmdPushConstants(cmds[c], layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, 4, &iterations[c]);
      vkCmdDispatch(cmds[c], 1, 1, 1);
      VkMemoryBarrier host = {T(MEMORY_BARRIER), .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
      vkCmdPipelineBarrier(cmds[c], VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &host, 0, NULL, 0, NULL);
      CHECK(vkEndCommandBuffer(cmds[c]));
      uint32_t v = 1;
      for (uint32_t i = 0; i < iterations[c]; i++)
         v = (v * 1664525u + 1013904223u) ^ (v >> 13);
      expected[c] = v;
   }
   VkSemaphoreCreateInfo sci = {T(SEMAPHORE_CREATE_INFO)};
   VkSemaphore sem;
   CHECK(vkCreateSemaphore(device, &sci, NULL, &sem));
   VkFenceCreateInfo fci = {T(FENCE_CREATE_INFO)};
   VkFence fence;
   CHECK(vkCreateFence(device, &fci, NULL, &fence));
   const VkPipelineStageFlags all = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
   static const char *const names[] = {"idle", "pending", "covered"};
   double *submit_us = malloc(rounds * sizeof(double)), *done_us = malloc(rounds * sizeof(double));
   if (!submit_us || !done_us) return 1;
   for (int mode = 0; mode < 3; mode++) {
      early[mode] = 0;
      unsigned wrong = 0;
      for (unsigned r = 0; r < rounds; r++) {
         map[0] = map[64] = 0;
         __sync_synchronize();
         /* the semaphore's signal: alone for "idle", with the short dispatch for "pending", with the only one for
          * "covered" */
         VkSubmitInfo first = {T(SUBMIT_INFO), .commandBufferCount = mode != 0, .pCommandBuffers = &cmds[mode == 2],
            .signalSemaphoreCount = 1, .pSignalSemaphores = &sem};
         CHECK(vkQueueSubmit(queue, 1, &first, VK_NULL_HANDLE));
         if (mode == 0) CHECK(vkQueueWaitIdle(queue));
         if (mode != 2) {
            VkSubmitInfo work = {T(SUBMIT_INFO), .commandBufferCount = 1, .pCommandBuffers = &cmds[1]};
            CHECK(vkQueueSubmit(queue, 1, &work, VK_NULL_HANDLE));
         }
         VkSubmitInfo empty = {T(SUBMIT_INFO), .waitSemaphoreCount = 1, .pWaitSemaphores = &sem, .pWaitDstStageMask = &all};
         const double t0 = now_us();
         CHECK(vkQueueSubmit(queue, 1, &empty, fence));
         submit_us[r] = now_us() - t0;
         CHECK(vkWaitForFences(device, 1, &fence, VK_TRUE, 5000000000ull));
         done_us[r] = now_us() - t0;
         early[mode] += map[64] != expected[1] || (mode == 1 && map[0] != expected[0]);
         CHECK(vkQueueWaitIdle(queue));
         wrong += map[64] != expected[1];
         CHECK(vkResetFences(device, 1, &fence));
      }
      qsort(submit_us, rounds, sizeof(double), cmp_double);
      qsort(done_us, rounds, sizeof(double), cmp_double);
      printf("ORDER %s early=%u/%u wrong_after_idle=%u submit_us=%.0f fence_us=%.0f\n", names[mode], early[mode], rounds,
             wrong, submit_us[rounds / 2], done_us[rounds / 2]);
      early[mode] += wrong;
   }
   return 0;
}

static int
lost_test(void)
{
   LOAD(vkCreateFence); LOAD(vkQueueSubmit); LOAD(vkGetFenceFdKHR); LOAD(vkGetFenceStatus);
   for (int i = 0; i < 40; i++) {
      VkExportFenceCreateInfo export = {T(EXPORT_FENCE_CREATE_INFO), .handleTypes = VK_EXTERNAL_FENCE_HANDLE_TYPE_SYNC_FD_BIT};
      VkFenceCreateInfo fci = {T(FENCE_CREATE_INFO), .pNext = &export};
      VkFence fence;
      CHECK(vkCreateFence(device, &fci, NULL, &fence));
      VkSubmitInfo submit = {T(SUBMIT_INFO)};
      const VkResult r = vkQueueSubmit(queue, 1, &submit, fence);
      if (r == VK_ERROR_DEVICE_LOST) {
         printf("LOST submission %d: device lost\n", i);
         return i == 0;
      }
      CHECK(r);
      VkFenceGetFdInfoKHR info = {T(FENCE_GET_FD_INFO_KHR), .fence = fence, .handleType = VK_EXTERNAL_FENCE_HANDLE_TYPE_SYNC_FD_BIT};
      struct pollfd p = {.fd = -1, .events = POLLIN};
      CHECK(vkGetFenceFdKHR(device, &info, &p.fd));
      const double t0 = now_us();
      const int ready = p.fd < 0 ? 1 : poll(&p, 1, 3000);
      if (ready <= 0 || now_us() - t0 > 50e3)
         printf("LOST submission %d: sync file %s after %.1f ms\n", i, ready > 0 ? "signaled" : "STILL PENDING", (now_us() - t0) / 1e3);
      if (ready <= 0)
         return 1;
      close(p.fd);
   }
   printf("LOST no submission was lost (KBASE_CSF_TEST_LOST not set?)\n");
   return 1;
}

#define SIZE 64
static int
view_test(unsigned *bad)
{
   LOAD(vkCreateShaderModule); LOAD(vkCreatePipelineLayout); LOAD(vkCreateGraphicsPipelines); LOAD(vkCreateImage);
   LOAD(vkGetImageMemoryRequirements); LOAD(vkAllocateMemory); LOAD(vkBindImageMemory); LOAD(vkCreateImageView);
   LOAD(vkCreateCommandPool); LOAD(vkAllocateCommandBuffers); LOAD(vkBeginCommandBuffer); LOAD(vkEndCommandBuffer);
   LOAD(vkCmdPipelineBarrier); LOAD(vkCmdBeginRendering); LOAD(vkCmdEndRendering); LOAD(vkCmdBindPipeline);
   LOAD(vkCmdPushConstants); LOAD(vkCmdDraw); LOAD(vkCmdCopyImageToBuffer); LOAD(vkQueueSubmit); LOAD(vkQueueWaitIdle);

   const VkFormat format = VK_FORMAT_R32G32_UINT;
   VkImageCreateInfo ici = {T(IMAGE_CREATE_INFO), .imageType = VK_IMAGE_TYPE_2D, .format = format, .extent = {SIZE, SIZE, 1},
      .mipLevels = 1, .arrayLayers = 2, .samples = 1, .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
   VkImage image;
   CHECK(vkCreateImage(device, &ici, NULL, &image));
   VkMemoryRequirements req;
   vkGetImageMemoryRequirements(device, image, &req);
   VkMemoryAllocateInfo mai = {T(MEMORY_ALLOCATE_INFO), .allocationSize = req.size, .memoryTypeIndex = memory_type(req.memoryTypeBits, 0)};
   VkDeviceMemory memory;
   CHECK(vkAllocateMemory(device, &mai, NULL, &memory));
   CHECK(vkBindImageMemory(device, image, memory, 0));
   const VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 2};
   VkImageViewCreateInfo vci = {T(IMAGE_VIEW_CREATE_INFO), .image = image, .viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY, .format = format, .subresourceRange = range};
   VkImageView view;
   CHECK(vkCreateImageView(device, &vci, NULL, &view));
   VkBuffer buffer;
   uint32_t *map;
   if (make_buffer(SIZE * SIZE * 8 * 2, &buffer, (void **)&map)) return 1;

   VkPipelineShaderStageCreateInfo stages[2];
   for (int i = 0; i < 2; i++) {
      VkShaderModuleCreateInfo smi = {T(SHADER_MODULE_CREATE_INFO), .codeSize = i ? sizeof(order_fs_spv) : sizeof(order_vs_spv),
         .pCode = i ? order_fs_spv : order_vs_spv};
      stages[i] = (VkPipelineShaderStageCreateInfo){T(PIPELINE_SHADER_STAGE_CREATE_INFO),
         .stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT, .pName = "main"};
      CHECK(vkCreateShaderModule(device, &smi, NULL, &stages[i].module));
   }
   VkPushConstantRange push = {VK_SHADER_STAGE_VERTEX_BIT, 0, 4};
   VkPipelineLayoutCreateInfo pli = {T(PIPELINE_LAYOUT_CREATE_INFO), .pushConstantRangeCount = 1, .pPushConstantRanges = &push};
   VkPipelineLayout layout;
   CHECK(vkCreatePipelineLayout(device, &pli, NULL, &layout));
   VkPipelineVertexInputStateCreateInfo vis = {T(PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO)};
   VkPipelineInputAssemblyStateCreateInfo ias = {T(PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO), .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP};
   VkViewport vp = {0, 0, SIZE, SIZE, 0, 1};
   VkRect2D sc = {{0, 0}, {SIZE, SIZE}};
   VkPipelineViewportStateCreateInfo vps = {T(PIPELINE_VIEWPORT_STATE_CREATE_INFO), .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sc};
   VkPipelineRasterizationStateCreateInfo rs = {T(PIPELINE_RASTERIZATION_STATE_CREATE_INFO), .lineWidth = 1};
   VkPipelineMultisampleStateCreateInfo ms = {T(PIPELINE_MULTISAMPLE_STATE_CREATE_INFO), .rasterizationSamples = 1};
   VkPipelineColorBlendAttachmentState ba = {.colorWriteMask = 15};
   VkPipelineColorBlendStateCreateInfo cb = {T(PIPELINE_COLOR_BLEND_STATE_CREATE_INFO), .attachmentCount = 1, .pAttachments = &ba};
   VkPipelineRenderingCreateInfo ri = {T(PIPELINE_RENDERING_CREATE_INFO), .viewMask = 3, .colorAttachmentCount = 1, .pColorAttachmentFormats = &format};
   VkGraphicsPipelineCreateInfo gpi = {T(GRAPHICS_PIPELINE_CREATE_INFO), .pNext = &ri, .stageCount = 2, .pStages = stages,
      .pVertexInputState = &vis, .pInputAssemblyState = &ias, .pViewportState = &vps, .pRasterizationState = &rs,
      .pMultisampleState = &ms, .pColorBlendState = &cb, .layout = layout};
   VkPipeline pipeline;
   CHECK(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &gpi, NULL, &pipeline));

   VkCommandPoolCreateInfo pci = {T(COMMAND_POOL_CREATE_INFO), .queueFamilyIndex = family};
   VkCommandPool pool;
   CHECK(vkCreateCommandPool(device, &pci, NULL, &pool));
   VkCommandBufferAllocateInfo cai = {T(COMMAND_BUFFER_ALLOCATE_INFO), .commandPool = pool, .commandBufferCount = 1};
   VkCommandBuffer cmd;
   CHECK(vkAllocateCommandBuffers(device, &cai, &cmd));
   VkCommandBufferBeginInfo begin = {T(COMMAND_BUFFER_BEGIN_INFO)};
   CHECK(vkBeginCommandBuffer(cmd, &begin));
   VkImageMemoryBarrier ib = {T(IMAGE_MEMORY_BARRIER), .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
      .newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = image, .subresourceRange = range};
   vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, NULL, 0, NULL, 1, &ib);
   VkRenderingAttachmentInfo att = {T(RENDERING_ATTACHMENT_INFO), .imageView = view, .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
      .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
   VkRenderingInfo info = {T(RENDERING_INFO), .renderArea = sc, .layerCount = 1, .viewMask = 3, .colorAttachmentCount = 1, .pColorAttachments = &att};
   vkCmdBeginRendering(cmd, &info);
   vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
   const uint32_t salt = 0x1000;
   vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, 4, &salt);
   vkCmdDraw(cmd, 4, 2, 0, 0);
   vkCmdEndRendering(cmd);
   ib.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
   ib.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
   ib.oldLayout = ib.newLayout;
   ib.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
   vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &ib);
   VkBufferImageCopy copy = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 2}, .imageExtent = {SIZE, SIZE, 1}};
   vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &copy);
   VkMemoryBarrier host = {T(MEMORY_BARRIER), .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
   vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &host, 0, NULL, 0, NULL);
   CHECK(vkEndCommandBuffer(cmd));
   VkSubmitInfo submit = {T(SUBMIT_INFO), .commandBufferCount = 1, .pCommandBuffers = &cmd};
   CHECK(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE));
   CHECK(vkQueueWaitIdle(queue));
   for (uint32_t l = 0; l < 2; l++) {
      unsigned vs = 0, fs = 0;
      for (uint32_t i = 0; i < SIZE * SIZE; i++) {
         const uint32_t *t = map + (l * SIZE * SIZE + i) * 2;
         vs += t[0] != salt + 1 + l * 16 + (i % SIZE >= SIZE / 2) * 64;
         fs += t[1] != l;
      }
      const uint32_t *t = map + l * SIZE * SIZE * 2;
      printf("VIEW layer %u vertex_bad=%u fragment_bad=%u of %u, left=%#x/%u right=%#x/%u\n", l, vs, fs, SIZE * SIZE,
             t[0], t[1], t[2 * (SIZE - 1)], t[2 * (SIZE - 1) + 1]);
      *bad += vs + fs;
   }
   return 0;
}

int
main(int argc, char **argv)
{
   setbuf(stdout, NULL);
   if (argc < 2) { fprintf(stderr, "usage: see the source\n"); return 2; }
   const char *what = argc > 2 ? argv[2] : "all";
   const unsigned rounds = argc > 3 ? strtoul(argv[3], NULL, 10) : 20;
   if (!rounds || rounds > 10000) return 2;
   void *library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
   if (!library) { fprintf(stderr, "%s\n", dlerror()); return 1; }
   get = (PFN_vkGetInstanceProcAddr)dlsym(library, "vk_icdGetInstanceProcAddr");
   PFN_vkCreateInstance create = NULL;
   if (!get) {
      hwvulkan_device_t *hal = NULL;
      hwvulkan_module_t *module = dlsym(library, HAL_MODULE_INFO_SYM_AS_STR);
      if (!module || module->common.methods->open(&module->common, HWVULKAN_DEVICE_0, (hw_device_t **)&hal)) return 1;
      get = hal->GetInstanceProcAddr;
      create = hal->CreateInstance;
   }
   if (!create) create = (PFN_vkCreateInstance)get(NULL, "vkCreateInstance");
   VkApplicationInfo app = {T(APPLICATION_INFO), .pApplicationName = "g2_order", .apiVersion = VK_API_VERSION_1_3};
   VkInstanceCreateInfo ici = {T(INSTANCE_CREATE_INFO), .pApplicationInfo = &app};
   CHECK(create(&ici, NULL, &instance));
   LOAD(vkEnumeratePhysicalDevices); LOAD(vkGetPhysicalDeviceQueueFamilyProperties); LOAD(vkGetPhysicalDeviceMemoryProperties);
   LOAD(vkCreateDevice); LOAD(vkGetDeviceQueue);
   uint32_t n = 1;
   CHECK(vkEnumeratePhysicalDevices(instance, &n, &physical));
   vkGetPhysicalDeviceMemoryProperties(physical, &mp);
   VkQueueFamilyProperties families[8];
   n = 8;
   vkGetPhysicalDeviceQueueFamilyProperties(physical, &n, families);
   const VkQueueFlags both = VK_QUEUE_COMPUTE_BIT | VK_QUEUE_GRAPHICS_BIT;
   while (family < n && (families[family].queueFlags & both) != both) family++;
   if (family == n) return 1;
   const float priority = 1;
   VkDeviceQueueCreateInfo qci = {T(DEVICE_QUEUE_CREATE_INFO), .queueFamilyIndex = family, .queueCount = 1, .pQueuePriorities = &priority};
   VkPhysicalDeviceVulkan13Features f13 = {T(PHYSICAL_DEVICE_VULKAN_1_3_FEATURES), .dynamicRendering = VK_TRUE};
   VkPhysicalDeviceVulkan11Features f11 = {T(PHYSICAL_DEVICE_VULKAN_1_1_FEATURES), .pNext = &f13, .multiview = VK_TRUE};
   const int lost = !strcmp(what, "lost");
   const char *const fence_fd = VK_KHR_EXTERNAL_FENCE_FD_EXTENSION_NAME;
   VkDeviceCreateInfo dci = {T(DEVICE_CREATE_INFO), .pNext = &f11, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qci,
      .enabledExtensionCount = lost, .ppEnabledExtensionNames = &fence_fd};
   CHECK(vkCreateDevice(physical, &dci, NULL, &device));
   vkGetDeviceQueue(device, family, 0, &queue);

   unsigned early[3] = {0}, bad = 0;
   if (lost) {
      const int r = lost_test();
      printf("ORDER_RESULT %s\n", r ? "FAIL" : "PASS");
      fflush(stdout);
      _exit(r);
   }
   if (strcmp(what, "view") && order_test(rounds, early)) return 1;
   if (strcmp(what, "order") && view_test(&bad)) return 1;
   const int fail = early[0] || early[1] || early[2] || bad;
   printf("ORDER_RESULT %s\n", fail ? "FAIL" : "PASS");
   fflush(stdout);
   _exit(fail); /* skip the driver's exit handlers */
}
