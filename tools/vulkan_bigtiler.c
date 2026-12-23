/* A very large pass whose tiling starts on the vertex/tiler queue while the fragment queue is still busy with the
 * pass before it, so that the tiler heap (64 chunks x 2 MB in the driver) can run out and incremental rendering has to
 * start. A driver bug shows as a hang or as wrong pixels.
 *
 * usage: vulkan_bigtiler <driver.so> [iters] [mb]       (defaults 3, all of 32 160 400)
 * One case = one primary command buffer with one fence:
 *   pass A  dynamic rendering, R32_UINT colour + D32 depth, clear, 256 instanced cells (two triangles each) with a
 *           slow fragment shader (integer loop, 200 iterations on 1024x1024, 3200 on 256x256, same total work;
 *           BIGTILER_LOOPS=<n> changes the 200).
 *   barrier bar 0 ALL_COMMANDS/MEMORY_WRITE -> ALL_COMMANDS/MEMORY_READ|WRITE
 *           bar 1 VERTEX_SHADER|COLOR_ATTACHMENT_OUTPUT|LATE_FRAGMENT_TESTS -> FRAGMENT_SHADER|COLOR_ATTACHMENT_OUTPUT|
 *                 EARLY_FRAGMENT_TESTS (attachment accesses)
 *           bar 2 bar 0, a 4 KB vkCmdCopyBuffer, bar 0
 *   pass B  1024x1024, layers of 32768 rectangles (8x4 pixels, two triangles, 6 vertices each, 8 flat vec4 varyings:
 *           144 bytes a vertex) scattered over the image; the number of layers is round(mb MiB / 27 MiB), the last
 *           (nearest) layer wins every pixel under depth test LESS. draws 1 = one vkCmdDraw, 64 = the same instances
 *           split over 64 vkCmdDraw with firstInstance. same 1 = pass B uses pass A's attachments, render area and
 *           (LOAD / STORE) ops, both 1024x1024; 0 = its own images, A is 256x256.
 *   copy both images out and compare every pixel on the CPU.
 * Cases are bar x same x mb x draws, `iters` times each. A wait over 10 s prints `HANG <case>` and exits 2 at once.
 * Wrong cases print `<case> bad=<pixels> first=<x,y> got=.. want=..`; the end line is
 * `BIGTILER_RESULT bad=<cases wrong> cases=<n>`. Exit 0 only when nothing was wrong.
 */
#define _POSIX_C_SOURCE 200809L
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "bigtiler_spv.h"

#define CHECK(call) do { VkResult r_ = (call); if (r_ != VK_SUCCESS) { \
   fprintf(stderr, "%s failed: %d\n", #call, r_); exit(1); } } while (0)
#define NEED(cond, msg) do { if (!(cond)) { fprintf(stderr, "bigtiler: %s\n", msg); exit(1); } } while (0)
#define FUNCS(F) \
   F(vkGetDeviceQueue) F(vkCreateBuffer) F(vkGetBufferMemoryRequirements) F(vkAllocateMemory) F(vkBindBufferMemory) \
   F(vkMapMemory) F(vkCreateImage) F(vkGetImageMemoryRequirements) F(vkBindImageMemory) F(vkCreateImageView) \
   F(vkCreateShaderModule) F(vkCreatePipelineLayout) F(vkCreateGraphicsPipelines) F(vkCreateCommandPool) \
   F(vkAllocateCommandBuffers) F(vkBeginCommandBuffer) F(vkEndCommandBuffer) F(vkCmdPipelineBarrier2) \
   F(vkCmdBeginRendering) F(vkCmdEndRendering) F(vkCmdBindPipeline) F(vkCmdPushConstants) F(vkCmdSetViewport) \
   F(vkCmdSetScissor) F(vkCmdDraw) F(vkCmdCopyBuffer) F(vkCmdCopyImageToBuffer) F(vkCreateFence) F(vkResetFences) \
   F(vkQueueSubmit) F(vkWaitForFences)
#define F(n) static PFN_##n n;
FUNCS(F)
#undef F

#define SMALL 256u
#define BIG 1024u
#define RECTS_PER_LAYER 32768u
#define VERTS_PER_LAYER (RECTS_PER_LAYER * 6u)
#define VERTEX_BYTES 144u
#define LAYER_BYTES ((uint64_t)VERTS_PER_LAYER * VERTEX_BYTES)
#define COLOR_FORMAT VK_FORMAT_R32_UINT
#define DEPTH_FORMAT VK_FORMAT_D32_SFLOAT
#define WAIT_NS 10000000000ull

static VkDevice device;
static VkPhysicalDeviceMemoryProperties mp;
static VkCommandBuffer cmd;

typedef struct { VkImage image; VkImageView view; } Image;
struct push { uint32_t w, loops, zero, layers; };

static VkDeviceMemory
memory(uint32_t bits, VkMemoryPropertyFlags want, VkDeviceSize size)
{
   uint32_t t = 0;
   while (t < mp.memoryTypeCount && (!(bits & (1u << t)) || (mp.memoryTypes[t].propertyFlags & want) != want)) t++;
   NEED(t < mp.memoryTypeCount, "no memory type for the request");
   VkMemoryAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = size, .memoryTypeIndex = t};
   VkDeviceMemory m;
   CHECK(vkAllocateMemory(device, &ai, NULL, &m));
   return m;
}
static VkBuffer
host_buffer(VkDeviceSize size, uint32_t **map)
{
   VkBufferCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size,
      .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT};
   VkBuffer b;
   CHECK(vkCreateBuffer(device, &ci, NULL, &b));
   VkMemoryRequirements mr;
   vkGetBufferMemoryRequirements(device, b, &mr);
   VkDeviceMemory m = memory(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, mr.size);
   CHECK(vkBindBufferMemory(device, b, m, 0));
   CHECK(vkMapMemory(device, m, 0, VK_WHOLE_SIZE, 0, (void **)map));
   return b;
}
static Image
image(VkFormat format, uint32_t span, VkImageUsageFlags usage, VkImageAspectFlags aspect)
{
   Image t;
   VkImageCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = format,
      .extent = {span, span, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT,
      .tiling = VK_IMAGE_TILING_OPTIMAL, .usage = usage};
   CHECK(vkCreateImage(device, &ici, NULL, &t.image));
   VkMemoryRequirements mr;
   vkGetImageMemoryRequirements(device, t.image, &mr);
   CHECK(vkBindImageMemory(device, t.image, memory(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, mr.size), 0));
   VkImageViewCreateInfo vci = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = t.image,
      .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = format, .subresourceRange = {aspect, 0, 1, 0, 1}};
   CHECK(vkCreateImageView(device, &vci, NULL, &t.view));
   return t;
}

static void
mem_barrier(VkPipelineStageFlags2 ss, VkAccessFlags2 sa, VkPipelineStageFlags2 ds, VkAccessFlags2 da)
{
   VkMemoryBarrier2 m = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, .srcStageMask = ss, .srcAccessMask = sa,
      .dstStageMask = ds, .dstAccessMask = da};
   VkDependencyInfo d = {.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .memoryBarrierCount = 1, .pMemoryBarriers = &m};
   vkCmdPipelineBarrier2(cmd, &d);
}
static void
bar0(void)
{
   mem_barrier(VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT,
               VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT);
}
static void
layout_barrier(VkImage img, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to)
{
   VkImageMemoryBarrier2 b = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
      .srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, .srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT,
      .dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
      .dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT,
      .oldLayout = from, .newLayout = to, .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = img, .subresourceRange = {aspect, 0, 1, 0, 1}};
   VkDependencyInfo d = {.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &b};
   vkCmdPipelineBarrier2(cmd, &d);
}
static void
barrier_between(uint32_t bar, VkBuffer scratch)
{
   if (bar == 1) {
      mem_barrier(VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT |
                     VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                  VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                  VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT |
                     VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT,
                  VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT |
                     VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                     VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
      return;
   }
   bar0();
   if (bar == 2) {
      VkBufferCopy r = {0, 4096, 4096};
      vkCmdCopyBuffer(cmd, scratch, scratch, 1, &r);
      bar0();
   }
}

static VkShaderModule
shader(const uint32_t *code, size_t bytes)
{
   VkShaderModuleCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = bytes, .pCode = code};
   VkShaderModule m;
   CHECK(vkCreateShaderModule(device, &ci, NULL, &m));
   return m;
}
static VkPipeline
pipeline(VkPipelineLayout layout, const uint32_t *vs, size_t vs_bytes, const uint32_t *fs, size_t fs_bytes)
{
   VkPipelineShaderStageCreateInfo st[2] = {
      {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT,
         .module = shader(vs, vs_bytes), .pName = "main"},
      {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
         .module = shader(fs, fs_bytes), .pName = "main"}};
   VkPipelineVertexInputStateCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
   VkPipelineInputAssemblyStateCreateInfo ia = {.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
      .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
   VkPipelineViewportStateCreateInfo vp = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
      .viewportCount = 1, .scissorCount = 1};
   VkPipelineRasterizationStateCreateInfo rs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
      .polygonMode = VK_POLYGON_MODE_FILL, .cullMode = VK_CULL_MODE_NONE, .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE,
      .lineWidth = 1.0f};
   VkPipelineMultisampleStateCreateInfo ms = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
      .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
   VkPipelineDepthStencilStateCreateInfo ds = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
      .depthTestEnable = VK_TRUE, .depthWriteEnable = VK_TRUE, .depthCompareOp = VK_COMPARE_OP_LESS};
   VkPipelineColorBlendAttachmentState cba = {.colorWriteMask = 0xf};
   VkPipelineColorBlendStateCreateInfo cb = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
      .attachmentCount = 1, .pAttachments = &cba};
   const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
   VkPipelineDynamicStateCreateInfo dy = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
      .dynamicStateCount = 2, .pDynamicStates = dyn};
   const VkFormat cf = COLOR_FORMAT;
   VkPipelineRenderingCreateInfo ri = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
      .colorAttachmentCount = 1, .pColorAttachmentFormats = &cf, .depthAttachmentFormat = DEPTH_FORMAT};
   VkGraphicsPipelineCreateInfo gi = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .pNext = &ri,
      .stageCount = 2, .pStages = st, .pVertexInputState = &vi, .pInputAssemblyState = &ia, .pViewportState = &vp,
      .pRasterizationState = &rs, .pMultisampleState = &ms, .pDepthStencilState = &ds, .pColorBlendState = &cb,
      .pDynamicState = &dy, .layout = layout};
   VkPipeline p;
   CHECK(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &gi, NULL, &p));
   return p;
}

/* What the shaders compute, on the CPU. */
static uint32_t
want_a(uint32_t x, uint32_t y, uint32_t span)
{
   uint32_t cell = (y / (span / 16)) * 16 + x / (span / 16);
   return 0xA0000000u ^ (cell << 20) ^ (y << 10) ^ x;
}
static uint32_t
want_b(uint32_t x, uint32_t y, uint32_t layers)
{
   uint32_t layer = layers - 1, rx = x / 8, ry = y / 4, c = 0x9E3779B9u;
   for (uint32_t k = 0; k < 8; k++)
      c = (c * 16777619u) ^ ((layer + k) * 3u + (rx + 2 * k) * 5u + (ry + 3 * k) * 7u + (k * 11u + ((rx * ry) & 255u)));
   return c ^ (y << 10) ^ x;
}
static uint32_t
compare(const uint32_t *got, uint32_t span, int is_b, uint32_t layers, uint32_t *fx, uint32_t *fy, uint32_t *g, uint32_t *w)
{
   uint32_t bad = 0;
   for (uint32_t y = 0; y < span; y++)
      for (uint32_t x = 0; x < span; x++) {
         const uint32_t want = is_b ? want_b(x, y, layers) : want_a(x, y, span);
         if (got[y * span + x] == want) continue;
         if (!bad) { *fx = x; *fy = y; *g = got[y * span + x]; *w = want; }
         bad++;
      }
   return bad;
}

int
main(int argc, char **argv)
{
   void *library = argc > 1 ? dlopen(argv[1], RTLD_NOW | RTLD_LOCAL) : NULL;
   if (!library) { fprintf(stderr, "usage: %s driver.so [iters] [mb] (%s)\n", argv[0], argc > 1 ? dlerror() : ""); return 2; }
   const uint32_t iters = argc > 2 ? (uint32_t)atoi(argv[2]) : 3;
   const uint32_t only_mb = argc > 3 ? (uint32_t)atoi(argv[3]) : 0;
   const uint32_t base_loops = getenv("BIGTILER_LOOPS") ? (uint32_t)atoi(getenv("BIGTILER_LOOPS")) : 200;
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
   VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "g2_bigtiler", .apiVersion = VK_API_VERSION_1_3};
   VkInstanceCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
   VkInstance instance;
   CHECK(create(&ici, NULL, &instance));
#define I(n) PFN_##n n = (PFN_##n)get(instance, #n); NEED(n, #n " missing")
   I(vkEnumeratePhysicalDevices); I(vkGetPhysicalDeviceProperties); I(vkGetPhysicalDeviceMemoryProperties);
   I(vkGetPhysicalDeviceFeatures2); I(vkGetPhysicalDeviceFormatProperties); I(vkCreateDevice); I(vkGetDeviceProcAddr);
   uint32_t n = 1;
   VkPhysicalDevice physical;
   VkResult en = vkEnumeratePhysicalDevices(instance, &n, &physical);
   if (en != VK_SUCCESS && en != VK_INCOMPLETE) return 1;
   vkGetPhysicalDeviceMemoryProperties(physical, &mp);

   VkPhysicalDeviceProperties props;
   vkGetPhysicalDeviceProperties(physical, &props);
   const VkPhysicalDeviceLimits *lim = &props.limits;
   NEED(props.apiVersion >= VK_API_VERSION_1_3, "device is not Vulkan 1.3");
   NEED(lim->maxImageDimension2D >= BIG && lim->maxFramebufferWidth >= BIG && lim->maxFramebufferHeight >= BIG,
        "images or framebuffers smaller than 1024");
   NEED(lim->maxPushConstantsSize >= sizeof(struct push), "push constants too small");
   NEED(lim->maxVertexOutputComponents >= 36, "maxVertexOutputComponents < 36 (position + 8 vec4)");
   NEED(lim->maxFragmentInputComponents >= 36, "maxFragmentInputComponents < 36 (8 vec4 + FragCoord)");
   VkFormatProperties fp;
   vkGetPhysicalDeviceFormatProperties(physical, COLOR_FORMAT, &fp);
   NEED((fp.optimalTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT), "R32_UINT is not a colour attachment format");
   vkGetPhysicalDeviceFormatProperties(physical, DEPTH_FORMAT, &fp);
   NEED((fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT), "D32_SFLOAT is not a depth attachment format");
   VkPhysicalDeviceVulkan13Features have13 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
   VkPhysicalDeviceFeatures2 have = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &have13};
   vkGetPhysicalDeviceFeatures2(physical, &have);
   NEED(have13.dynamicRendering, "dynamicRendering not supported");
   NEED(have13.synchronization2, "synchronization2 not supported");

   float prio = 1.0f;
   VkDeviceQueueCreateInfo qi = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &prio};
   VkPhysicalDeviceVulkan13Features want13 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
      .dynamicRendering = VK_TRUE, .synchronization2 = VK_TRUE};
   VkDeviceCreateInfo di = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &want13, .queueCreateInfoCount = 1,
      .pQueueCreateInfos = &qi};
   CHECK(vkCreateDevice(physical, &di, NULL, &device));
#define F(f) f = (PFN_##f)vkGetDeviceProcAddr(device, #f); NEED(f, #f " missing");
   FUNCS(F)
#undef F
   VkQueue queue;
   vkGetDeviceQueue(device, 0, 0, &queue);
   VkCommandPoolCreateInfo cpi = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};
   VkCommandPool cp;
   CHECK(vkCreateCommandPool(device, &cpi, NULL, &cp));
   VkCommandBufferAllocateInfo cai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1};
   CHECK(vkAllocateCommandBuffers(device, &cai, &cmd));
   VkFenceCreateInfo fci = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
   VkFence fence;
   CHECK(vkCreateFence(device, &fci, NULL, &fence));

   const VkImageUsageFlags cu = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
   const Image color_a = image(COLOR_FORMAT, SMALL, cu, VK_IMAGE_ASPECT_COLOR_BIT);
   const Image depth_a = image(DEPTH_FORMAT, SMALL, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
   const Image color_b = image(COLOR_FORMAT, BIG, cu, VK_IMAGE_ASPECT_COLOR_BIT);
   const Image depth_b = image(DEPTH_FORMAT, BIG, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
   uint32_t *out_a, *out_b, *scratch_map;
   const VkBuffer back_a = host_buffer(SMALL * SMALL * 4, &out_a), back_b = host_buffer(BIG * BIG * 4, &out_b);
   const VkBuffer scratch = host_buffer(8192, &scratch_map);
   memset(scratch_map, 0x5a, 8192);

   VkPushConstantRange pcr = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(struct push)};
   VkPipelineLayoutCreateInfo pli = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
      .pushConstantRangeCount = 1, .pPushConstantRanges = &pcr};
   VkPipelineLayout layout;
   CHECK(vkCreatePipelineLayout(device, &pli, NULL, &layout));
   const VkPipeline pipe_a = pipeline(layout, a_vert_spv, sizeof a_vert_spv, a_frag_spv, sizeof a_frag_spv);
   const VkPipeline pipe_b = pipeline(layout, b_vert_spv, sizeof b_vert_spv, b_frag_spv, sizeof b_frag_spv);

   static const uint32_t mbs[3] = {32, 160, 400};
   uint32_t cases = 0, wrong_cases = 0;
   for (uint32_t bar = 0; bar < 3; bar++)
   for (uint32_t same = 0; same < 2; same++)
   for (uint32_t mi = 0; mi < 3; mi++)
   for (uint32_t draws = 1; draws <= 64; draws *= 64)
   for (uint32_t it = 0; it < iters; it++) {
      const uint32_t mb = mbs[mi];
      if (only_mb && mb != only_mb) continue;
      uint32_t layers = (uint32_t)(((uint64_t)mb * 1048576u + LAYER_BYTES / 2) / LAYER_BYTES);
      if (!layers) layers = 1;
      const uint32_t span_a = same ? BIG : SMALL;
      const Image ca = same ? color_b : color_a, da = same ? depth_b : depth_a;
      char name[96];
      snprintf(name, sizeof name, "bar=%u same=%u mb=%u draws=%u it=%u", bar, same, mb, draws, it);
      memset(out_a, 0xcd, SMALL * SMALL * 4);
      memset(out_b, 0xcd, BIG * BIG * 4);

      VkCommandBufferBeginInfo bi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
         .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
      CHECK(vkBeginCommandBuffer(cmd, &bi));
      if (!same) {
         layout_barrier(color_a.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
         layout_barrier(depth_a.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);
      }
      layout_barrier(color_b.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
      layout_barrier(depth_b.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);

      for (uint32_t pass = 0; pass < 2; pass++) {
         const int is_b = pass == 1;
         const uint32_t span = is_b ? BIG : span_a;
         const Image c = is_b ? color_b : ca, d = is_b ? depth_b : da;
         const int load = is_b && same;
         VkRenderingAttachmentInfo col = {.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = c.view,
            .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            .loadOp = load ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR,
            .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .clearValue.color.uint32 = {0xdeadbeefu, 0, 0, 0}};
         VkRenderingAttachmentInfo dep = {.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = d.view,
            .imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
            .loadOp = load ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR,
            .storeOp = (!is_b || same) ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE,
            .clearValue.depthStencil = {1.0f, 0}};
         VkRenderingInfo ri = {.sType = VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = {{0, 0}, {span, span}},
            .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &col, .pDepthAttachment = &dep};
         vkCmdBeginRendering(cmd, &ri);
         VkViewport vp = {0, 0, (float)span, (float)span, 0.0f, 1.0f};
         VkRect2D sc = {{0, 0}, {span, span}};
         vkCmdSetViewport(cmd, 0, 1, &vp);
         vkCmdSetScissor(cmd, 0, 1, &sc);
         vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, is_b ? pipe_b : pipe_a);
         struct push pc = {.w = span, .loops = base_loops * (span == SMALL ? 16 : 1), .zero = 0, .layers = layers};
         vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
         if (!is_b) {
            vkCmdDraw(cmd, 6, 256, 0, 0);
         } else {
            const uint32_t total = layers * RECTS_PER_LAYER, per = total / draws;
            for (uint32_t k = 0; k < draws; k++) vkCmdDraw(cmd, 6, per, 0, k * per);
         }
         vkCmdEndRendering(cmd);
         if (!is_b) barrier_between(bar, scratch);
      }

      bar0();
      if (!same)
         layout_barrier(color_a.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
      layout_barrier(color_b.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
      VkBufferImageCopy ra = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {SMALL, SMALL, 1}};
      VkBufferImageCopy rb = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {BIG, BIG, 1}};
      if (!same) vkCmdCopyImageToBuffer(cmd, color_a.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, back_a, 1, &ra);
      vkCmdCopyImageToBuffer(cmd, color_b.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, back_b, 1, &rb);
      mem_barrier(VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT,
                  VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT);
      CHECK(vkEndCommandBuffer(cmd));
      VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd};
      CHECK(vkResetFences(device, 1, &fence));
      CHECK(vkQueueSubmit(queue, 1, &si, fence));
      VkResult w = vkWaitForFences(device, 1, &fence, VK_TRUE, WAIT_NS);
      if (w == VK_TIMEOUT) { printf("HANG %s\n", name); fflush(stdout); _exit(2); }
      if (w != VK_SUCCESS) { printf("FAIL %s wait=%d\n", name, w); fflush(stdout); _exit(2); }

      uint32_t x = 0, y = 0, got = 0, want = 0, bad = 0, bx = 0, by = 0, bg = 0, bw = 0;
      if (!same) bad += compare(out_a, SMALL, 0, layers, &x, &y, &got, &want);
      if (bad) { bx = x; by = y; bg = got; bw = want; }
      uint32_t badb = compare(out_b, BIG, 1, layers, &x, &y, &got, &want);
      if (badb && !bad) { bx = x; by = y; bg = got; bw = want; }
      bad += badb;
      cases++;
      if (bad) {
         wrong_cases++;
         printf("%s bad=%u first=%u,%u got=0x%08x want=0x%08x\n", name, bad, bx, by, bg, bw);
         fflush(stdout);
      }
   }
   printf("BIGTILER_RESULT bad=%u cases=%u\n", wrong_cases, cases);
   return wrong_cases != 0;
}
