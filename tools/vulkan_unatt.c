/* Attachments that are bound with loadOp LOAD / storeOp STORE but not drawn in a render pass must
 * keep their memory contents exactly (used to validate skipping the preload / write-back of
 * unused attachments). Pass 1 fills colour A, colour B and depth Z with per-pixel hashes; pass 2
 * (dynamic rendering, everything LOAD/STORE) draws something that uses only a subset; the three
 * images are copied to the host and every pixel is compared with the host-side prediction.
 *
 * usage: vulkan_unatt <driver.so> [w] [h] [iters] [mode]       (defaults 256 256 50 0)
 *   mode 0: left half draws A only (depth test off). Expect A = gA left / fA right, B = fB, Z = fZ.
 *   mode 1: as 0 with depth test LESS (no write) at constant depth 0.5.
 *   mode 2: as 0 plus vkCmdClearAttachments of B and depth in the top-right quarter.
 *   mode 3: left half draws A and B (hA, hB) and depth 0.75 (ALWAYS, write on).
 *   mode 4: pass 2 split with suspend/resume: part 1 = mode 0 draw, part 2 = A+B+depth 0.75 draw
 *           into the bottom-left quarter.
 *   modes 5-8 (deferred clears, PANVK_G2_EMPTY_CLEAR): after pass 1 a pass with no draw clears
 *   A alone to CLEAR_WORD (B and Z keep the pass 1 values).
 *   mode 5: nothing else; the copy-out barrier must see the clear. Expect A = CLEAR_WORD.
 *   mode 6: the command buffer ends and is submitted right after the clear; copy-out in a
 *           second one. Expect A = CLEAR_WORD.
 *   mode 7: pass 2 with renderArea = left half, A drawn in the top-left quarter. Expect A = gA
 *           there and CLEAR_WORD elsewhere.
 *   mode 8: pass 2 whole (LOAD/STORE), A drawn in the top-left quarter. Expect the same.
 * UNATT_BMASK=full makes the A-only pipelines enable colour writes on attachment 1 although the
 * shader leaves it unwritten (undefined by the spec); the default (0) masks them off.
 * Prints one UNATT_RESULT line; exit 0 only when no byte differs.
 */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "unatt_spv.h"

#define CHECK(call) do { VkResult r = (call); if (r != VK_SUCCESS) { \
   fprintf(stderr, "%s failed: %d\n", #call, r); return 1; } } while (0)
#define LOAD(name) PFN_##name name = (PFN_##name)get(instance, #name); \
   if (!name) { fprintf(stderr, "%s missing\n", #name); return 1; }
#define DLOAD(name) PFN_##name name = (PFN_##name)get_dev(device, #name); \
   if (!name) { fprintf(stderr, "%s missing\n", #name); return 1; }

#define SALT_FA 0x1111u
#define SALT_FB 0x2222u
#define SALT_GA 0x3333u
#define SALT_HA 0x4444u
#define SALT_HB 0x5555u
#define CLEAR_WORD 0x40f08010u
/* UNATT_FMT (only with UNATT_BENCH, nothing is read back): colour format of A and B,
 * 0 R8G8B8A8_UNORM (default), 1 B10G11R11_UFLOAT, 2 R16G16B16A16_SFLOAT. */
static VkFormat color_format = VK_FORMAT_R8G8B8A8_UNORM;
#define COLOR_FORMAT color_format
#define DEPTH_FORMAT VK_FORMAT_D32_SFLOAT

struct params { uint32_t k; float w, h, z; float rect[4]; uint32_t smooth; };

static uint32_t
hash(uint32_t v)
{
   v ^= v >> 16; v *= 0x7feb352du; v ^= v >> 15; v *= 0x846ca68bu; v ^= v >> 16;
   return v;
}

static uint32_t
hf(uint32_t x, uint32_t y, uint32_t k, uint32_t salt)
{
   return hash(x * 0x9e3779b1u ^ y * 0x85ebca77u ^ k * 0xc2b2ae3du ^ salt);
}

/* fZ numerator: depth is (2 * n + 1) / 512 with n = (x*7 + y*13 + k) & 255, exact in float32 and
 * never equal to the constant draw depths 0.5 / 0.75. */
static uint32_t
zn(uint32_t x, uint32_t y, uint32_t k)
{
   return (x * 7u + y * 13u + k) & 255u;
}

static uint32_t
fbits(float f)
{
   uint32_t u;
   memcpy(&u, &f, sizeof(u));
   return u;
}

static uint32_t
memory_type(const VkPhysicalDeviceMemoryProperties *mp, uint32_t bits, VkMemoryPropertyFlags want)
{
   for (uint32_t t = 0; t < mp->memoryTypeCount; t++)
      if ((bits & (1u << t)) && (mp->memoryTypes[t].propertyFlags & want) == want)
         return t;
   return 0;
}

static VkResult
make_pipeline(PFN_vkCreateGraphicsPipelines create, VkDevice device, VkPipelineLayout layout,
              VkShaderModule vs, VkShaderModule fs, VkBool32 depth_test, VkBool32 depth_write,
              VkCompareOp compare, VkColorComponentFlags mask1, VkPipeline *out)
{
   VkPipelineShaderStageCreateInfo stages[2] = {
      {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
       .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = vs, .pName = "main"},
      {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
       .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = fs, .pName = "main"}};
   VkPipelineVertexInputStateCreateInfo vis = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
   VkPipelineInputAssemblyStateCreateInfo ias = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
      .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
   VkPipelineViewportStateCreateInfo vps = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
      .viewportCount = 1, .scissorCount = 1};
   VkPipelineRasterizationStateCreateInfo rs = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
      .polygonMode = VK_POLYGON_MODE_FILL, .cullMode = VK_CULL_MODE_NONE, .lineWidth = 1.0f};
   VkPipelineMultisampleStateCreateInfo ms = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
      .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
   VkPipelineDepthStencilStateCreateInfo dss = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
      .depthTestEnable = depth_test, .depthWriteEnable = depth_write, .depthCompareOp = compare};
   VkPipelineColorBlendAttachmentState cba[2] = {{.colorWriteMask = 0xf},
                                                 {.colorWriteMask = mask1}};
   VkPipelineColorBlendStateCreateInfo cbs = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
      .attachmentCount = 2, .pAttachments = cba};
   VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
   VkPipelineDynamicStateCreateInfo ds = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
      .dynamicStateCount = 2, .pDynamicStates = dyn};
   const VkFormat color_formats[2] = {COLOR_FORMAT, COLOR_FORMAT};
   VkPipelineRenderingCreateInfo ri = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
      .colorAttachmentCount = 2, .pColorAttachmentFormats = color_formats,
      .depthAttachmentFormat = DEPTH_FORMAT};
   VkGraphicsPipelineCreateInfo gpi = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
      .pNext = &ri, .stageCount = 2, .pStages = stages, .pVertexInputState = &vis,
      .pInputAssemblyState = &ias, .pViewportState = &vps, .pRasterizationState = &rs,
      .pMultisampleState = &ms, .pDepthStencilState = &dss, .pColorBlendState = &cbs,
      .pDynamicState = &ds, .layout = layout};
   return create(device, VK_NULL_HANDLE, 1, &gpi, NULL, out);
}

int
main(int argc, char **argv)
{
   setbuf(stdout, NULL);
   if (argc < 2)
      return 2;
   uint32_t w = argc > 2 ? strtoul(argv[2], NULL, 10) : 256;
   uint32_t h = argc > 3 ? strtoul(argv[3], NULL, 10) : 256;
   uint32_t iters = argc > 4 ? strtoul(argv[4], NULL, 10) : 50;
   uint32_t mode = argc > 5 ? strtoul(argv[5], NULL, 10) : 0;
   if (w < 2 || h < 2 || iters < 1 || mode > 8) {
      fprintf(stderr, "bad arguments (w,h >= 2, iters >= 1, mode 0..4)\n");
      return 2;
   }
   /* UNATT_BENCH, for counter captures: 1 = no copy-out and no check (two passes per iteration),
    * 2 = the same and pass 1 only in the first iteration (pass 2 alone after that, loading what
    * the iteration before left). */
   const char *be = getenv("UNATT_BENCH");
   const unsigned bench = be ? strtoul(be, NULL, 10) : 0;
   /* UNATT_BARRIER, the barrier between pass 1 and pass 2: 0 (default) a memory barrier from
    * all commands to all commands, 1 attachment stages only (fragment work after fragment
    * work), 2 none. */
   const char *ba_env = getenv("UNATT_BARRIER");
   const unsigned pass_barrier = ba_env ? strtoul(ba_env, NULL, 10) : 0;
   /* UNATT_SMOOTH=1: gradients instead of noise (content AFBC can compress); with UNATT_BENCH. */
   const char *sm_env = getenv("UNATT_SMOOTH");
   const uint32_t smooth = bench && sm_env ? strtoul(sm_env, NULL, 10) : 0;
   const char *fmt_env = getenv("UNATT_FMT");
   if (bench && fmt_env) {
      static const VkFormat fmts[] = {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_B10G11R11_UFLOAT_PACK32,
                                      VK_FORMAT_R16G16B16A16_SFLOAT};
      color_format = fmts[strtoul(fmt_env, NULL, 10) % 3];
   }
   const char *bm = getenv("UNATT_BMASK");
   const VkColorComponentFlags bmask = bm && !strcmp(bm, "full") ? 0xf : 0;
   const uint32_t hx = w / 2, hy = h / 2; /* left half is x < hx, top half is y < hy */

   void *library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
   if (!library) { fprintf(stderr, "%s\n", dlerror()); return 1; }
   PFN_vkGetInstanceProcAddr get = dlsym(library, "vk_icdGetInstanceProcAddr");
   PFN_vkCreateInstance create = NULL;
   if (!get) {
      hwvulkan_device_t *hal = NULL;
      hwvulkan_module_t *module = dlsym(library, HAL_MODULE_INFO_SYM_AS_STR);
      if (!module || module->common.methods->open(&module->common, HWVULKAN_DEVICE_0,
                                                 (hw_device_t **)&hal))
         return 1;
      get = hal->GetInstanceProcAddr;
      create = hal->CreateInstance;
   }
   if (!create)
      create = (PFN_vkCreateInstance)get(NULL, "vkCreateInstance");
   VkApplicationInfo application = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
      .pApplicationName = "g2_unatt", .apiVersion = VK_API_VERSION_1_3};
   VkInstanceCreateInfo instance_info = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
      .pApplicationInfo = &application};
   VkInstance instance;
   CHECK(create(&instance_info, NULL, &instance));
   LOAD(vkEnumeratePhysicalDevices);
   LOAD(vkGetPhysicalDeviceProperties);
   LOAD(vkGetPhysicalDeviceMemoryProperties);
   LOAD(vkCreateDevice);
   LOAD(vkGetDeviceProcAddr);
   PFN_vkGetDeviceProcAddr get_dev = vkGetDeviceProcAddr;
   uint32_t n = 1;
   VkPhysicalDevice physical;
   VkResult enum_result = vkEnumeratePhysicalDevices(instance, &n, &physical);
   if (enum_result != VK_SUCCESS && enum_result != VK_INCOMPLETE) {
      fprintf(stderr, "vkEnumeratePhysicalDevices failed: %d\n", enum_result);
      return 1;
   }
   VkPhysicalDeviceProperties props;
   vkGetPhysicalDeviceProperties(physical, &props);
   VkPhysicalDeviceMemoryProperties mp;
   vkGetPhysicalDeviceMemoryProperties(physical, &mp);
   float priority = 1.0f;
   VkDeviceQueueCreateInfo queue_info = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
      .queueFamilyIndex = 0, .queueCount = 1, .pQueuePriorities = &priority};
   VkPhysicalDeviceDynamicRenderingFeatures dr = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES,
      .dynamicRendering = VK_TRUE};
   const char *dr_ext = "VK_KHR_dynamic_rendering";
   const int core13 = props.apiVersion >= VK_API_VERSION_1_3;
   VkDeviceCreateInfo device_info = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
      .pNext = &dr, .queueCreateInfoCount = 1, .pQueueCreateInfos = &queue_info,
      .enabledExtensionCount = core13 ? 0 : 1, .ppEnabledExtensionNames = core13 ? NULL : &dr_ext};
   VkDevice device;
   CHECK(vkCreateDevice(physical, &device_info, NULL, &device));

   DLOAD(vkGetDeviceQueue); DLOAD(vkCreateBuffer); DLOAD(vkGetBufferMemoryRequirements);
   DLOAD(vkAllocateMemory); DLOAD(vkBindBufferMemory); DLOAD(vkMapMemory);
   DLOAD(vkCreateImage); DLOAD(vkGetImageMemoryRequirements); DLOAD(vkBindImageMemory);
   DLOAD(vkCreateImageView); DLOAD(vkCreateShaderModule); DLOAD(vkCreatePipelineLayout);
   DLOAD(vkCreateGraphicsPipelines); DLOAD(vkCreateCommandPool); DLOAD(vkAllocateCommandBuffers);
   DLOAD(vkBeginCommandBuffer); DLOAD(vkEndCommandBuffer); DLOAD(vkResetCommandBuffer);
   DLOAD(vkCmdBindPipeline); DLOAD(vkCmdPushConstants); DLOAD(vkCmdDraw);
   DLOAD(vkCmdSetViewport); DLOAD(vkCmdSetScissor); DLOAD(vkCmdPipelineBarrier);
   DLOAD(vkCmdCopyImageToBuffer); DLOAD(vkCmdClearAttachments);
   DLOAD(vkCreateFence); DLOAD(vkResetFences); DLOAD(vkQueueSubmit); DLOAD(vkWaitForFences);
   PFN_vkCmdBeginRendering vkCmdBeginRendering =
      (PFN_vkCmdBeginRendering)get_dev(device, "vkCmdBeginRendering");
   PFN_vkCmdEndRendering vkCmdEndRendering =
      (PFN_vkCmdEndRendering)get_dev(device, "vkCmdEndRendering");
   if (!vkCmdBeginRendering || !vkCmdEndRendering) {
      vkCmdBeginRendering = (PFN_vkCmdBeginRendering)get_dev(device, "vkCmdBeginRenderingKHR");
      vkCmdEndRendering = (PFN_vkCmdEndRendering)get_dev(device, "vkCmdEndRenderingKHR");
   }
   if (!vkCmdBeginRendering || !vkCmdEndRendering) {
      fprintf(stderr, "vkCmdBeginRendering/vkCmdEndRendering missing\n");
      return 1;
   }

   /* Images: colour A, colour B, depth Z, optimal tiling. */
   VkImage images[3];
   VkImageView views[3];
   for (int i = 0; i < 3; i++) {
      const int is_depth = i == 2;
      VkImageCreateInfo ii = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
         .imageType = VK_IMAGE_TYPE_2D, .format = is_depth ? DEPTH_FORMAT : COLOR_FORMAT,
         .extent = {w, h, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT,
         .tiling = VK_IMAGE_TILING_OPTIMAL,
         .usage = (is_depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT
                            : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) |
                  VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
         .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED};
      CHECK(vkCreateImage(device, &ii, NULL, &images[i]));
      VkMemoryRequirements req;
      vkGetImageMemoryRequirements(device, images[i], &req);
      VkMemoryAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
         .allocationSize = req.size,
         .memoryTypeIndex = memory_type(&mp, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
      VkDeviceMemory mem;
      CHECK(vkAllocateMemory(device, &ai, NULL, &mem));
      CHECK(vkBindImageMemory(device, images[i], mem, 0));
      VkImageViewCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
         .image = images[i], .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = ii.format,
         .subresourceRange = {is_depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT,
                              0, 1, 0, 1}};
      CHECK(vkCreateImageView(device, &vi, NULL, &views[i]));
   }
   const VkDeviceSize image_bytes = (VkDeviceSize)w * h * 4;
   VkBufferCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
      .size = image_bytes * 3, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT};
   VkBuffer readback;
   CHECK(vkCreateBuffer(device, &bi, NULL, &readback));
   VkMemoryRequirements breq;
   vkGetBufferMemoryRequirements(device, readback, &breq);
   VkMemoryAllocateInfo bai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
      .allocationSize = breq.size,
      .memoryTypeIndex = memory_type(&mp, breq.memoryTypeBits,
         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
   VkDeviceMemory bmem;
   CHECK(vkAllocateMemory(device, &bai, NULL, &bmem));
   CHECK(vkBindBufferMemory(device, readback, bmem, 0));
   uint8_t *mapped;
   CHECK(vkMapMemory(device, bmem, 0, VK_WHOLE_SIZE, 0, (void **)&mapped));
   const uint32_t *got_a = (const uint32_t *)mapped;
   const uint32_t *got_b = (const uint32_t *)(mapped + image_bytes);
   const uint32_t *got_z = (const uint32_t *)(mapped + image_bytes * 2);

   VkPushConstantRange pcr = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                              sizeof(struct params)};
   VkPipelineLayoutCreateInfo pli = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
      .pushConstantRangeCount = 1, .pPushConstantRanges = &pcr};
   VkPipelineLayout layout;
   CHECK(vkCreatePipelineLayout(device, &pli, NULL, &layout));

   const uint32_t *codes[4] = {unatt_vert_spv, unatt_fill_spv, unatt_a_spv, unatt_ab_spv};
   const size_t sizes[4] = {sizeof(unatt_vert_spv), sizeof(unatt_fill_spv), sizeof(unatt_a_spv),
                            sizeof(unatt_ab_spv)};
   VkShaderModule modules[4];
   for (int i = 0; i < 4; i++) {
      VkShaderModuleCreateInfo mi = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
         .codeSize = sizes[i], .pCode = codes[i]};
      CHECK(vkCreateShaderModule(device, &mi, NULL, &modules[i]));
   }
   VkPipeline pipe_fill, pipe_a, pipe_a_less, pipe_ab;
   CHECK(make_pipeline(vkCreateGraphicsPipelines, device, layout, modules[0], modules[1],
                       VK_TRUE, VK_TRUE, VK_COMPARE_OP_ALWAYS, 0xf, &pipe_fill));
   CHECK(make_pipeline(vkCreateGraphicsPipelines, device, layout, modules[0], modules[2],
                       VK_FALSE, VK_FALSE, VK_COMPARE_OP_ALWAYS, bmask, &pipe_a));
   CHECK(make_pipeline(vkCreateGraphicsPipelines, device, layout, modules[0], modules[2],
                       VK_TRUE, VK_FALSE, VK_COMPARE_OP_LESS, bmask, &pipe_a_less));
   CHECK(make_pipeline(vkCreateGraphicsPipelines, device, layout, modules[0], modules[3],
                       VK_TRUE, VK_TRUE, VK_COMPARE_OP_ALWAYS, 0xf, &pipe_ab));

   VkCommandPoolCreateInfo cpi = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};
   VkCommandPool cp;
   CHECK(vkCreateCommandPool(device, &cpi, NULL, &cp));
   VkCommandBufferAllocateInfo cbai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool = cp, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1};
   VkCommandBuffer cmd;
   CHECK(vkAllocateCommandBuffers(device, &cbai, &cmd));
   VkQueue queue;
   vkGetDeviceQueue(device, 0, 0, &queue);
   VkFenceCreateInfo fci = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
   VkFence fence;
   CHECK(vkCreateFence(device, &fci, NULL, &fence));

   const VkRect2D area = {{0, 0}, {w, h}};
   const VkViewport vp = {0, 0, (float)w, (float)h, 0, 1};
   const VkImageLayout color_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
   const VkImageLayout depth_layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
   const VkImageAspectFlags aspects[3] = {VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                                          VK_IMAGE_ASPECT_DEPTH_BIT};

   uint64_t bad_a = 0, bad_b = 0, bad_z = 0;
   long first_bad = -1;
   int examples = 0;

#define MISMATCH(name, x, y, got, want) do { \
   if (examples < 5) { examples++; \
      fprintf(stderr, "mismatch %s iter=%u x=%u y=%u got=0x%08x expected=0x%08x\n", name, k, \
              (x), (y), (got), (want)); } } while (0)

   for (uint32_t k = 1; k <= iters; k++) {
      CHECK(vkResetCommandBuffer(cmd, 0));
      VkCommandBufferBeginInfo cbbi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
         .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
      CHECK(vkBeginCommandBuffer(cmd, &cbbi));

      /* Pass 1 clears everything, so the old contents may be discarded. */
      VkImageMemoryBarrier to_att[3];
      for (int i = 0; i < 3; i++)
         to_att[i] = (VkImageMemoryBarrier){.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
            .dstAccessMask = i == 2 ? VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                                      VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT
                                    : VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                                      VK_ACCESS_COLOR_ATTACHMENT_READ_BIT,
            .oldLayout = bench == 2 && k > 1 ? (i == 2 ? depth_layout : color_layout)
                                             : VK_IMAGE_LAYOUT_UNDEFINED,
            .newLayout = i == 2 ? depth_layout : color_layout,
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = images[i],
            .subresourceRange = {aspects[i], 0, 1, 0, 1}};
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                           VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 3, to_att);

      /* Attachment descriptions for the two passes. */
      VkRenderingAttachmentInfo colors[2], depth;
      VkClearValue clear_color = {.color = {.float32 = {1.0f, 0.0f, 1.0f, 0.5f}}};
      VkClearValue clear_depth = {.depthStencil = {1.0f, 0}};
      for (int i = 0; i < 2; i++)
         colors[i] = (VkRenderingAttachmentInfo){
            .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = views[i],
            .imageLayout = color_layout, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
            .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .clearValue = clear_color};
      depth = (VkRenderingAttachmentInfo){
         .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = views[2],
         .imageLayout = depth_layout, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
         .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .clearValue = clear_depth};
      VkRenderingInfo ri = {.sType = VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = area,
         .layerCount = 1, .colorAttachmentCount = 2, .pColorAttachments = colors,
         .pDepthAttachment = &depth};

#define DRAW(pipe, zz, x0, y0, x1, y1) do { \
   vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, (pipe)); \
   vkCmdSetViewport(cmd, 0, 1, &vp); vkCmdSetScissor(cmd, 0, 1, &area); \
   struct params p = {k, (float)w, (float)h, (zz), {(float)(x0), (float)(y0), (float)(x1), (float)(y1)}, smooth}; \
   vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, \
                      0, sizeof(p), &p); \
   vkCmdDraw(cmd, 6, 1, 0, 0); } while (0)

      /* Pass 1: fill. */
      if (bench != 2 || k == 1) {
         vkCmdBeginRendering(cmd, &ri);
         DRAW(pipe_fill, 0.0f, 0, 0, w, h);
         vkCmdEndRendering(cmd);
      }

      VkMemoryBarrier all = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
         .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT,
         .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
      const VkPipelineStageFlags att_stages = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                                              VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                                              VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
      VkMemoryBarrier att = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
         .srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                          VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
         .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                          VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                          VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                          VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT};
      if (pass_barrier == 0)
         vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                              VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &all, 0, NULL, 0, NULL);
      else if (pass_barrier == 1)
         vkCmdPipelineBarrier(cmd, att_stages, att_stages, 0, 1, &att, 0, NULL, 0, NULL);

      if (mode >= 5) {
         VkRenderingAttachmentInfo ca0 = colors[0];
         ca0.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
         ca0.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
         ca0.clearValue = (VkClearValue){.color = {.float32 = {16.0f / 255.0f, 128.0f / 255.0f,
                                                              240.0f / 255.0f, 64.0f / 255.0f}}};
         VkRenderingInfo ri0 = {.sType = VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = area,
            .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &ca0};
         vkCmdBeginRendering(cmd, &ri0);
         vkCmdEndRendering(cmd);
         vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                              VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &all, 0, NULL, 0, NULL);
         if (mode == 6) {
            CHECK(vkEndCommandBuffer(cmd));
            CHECK(vkResetFences(device, 1, &fence));
            VkSubmitInfo si0 = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1,
               .pCommandBuffers = &cmd};
            CHECK(vkQueueSubmit(queue, 1, &si0, fence));
            CHECK(vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_C(30000000000)));
            CHECK(vkResetCommandBuffer(cmd, 0));
            CHECK(vkBeginCommandBuffer(cmd, &cbbi));
         }
      }

      /* Pass 2: all attachments LOAD/STORE. */
      for (int i = 0; i < 2; i++)
         colors[i].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      if (mode == 0 || mode == 1 || mode == 2) {
         vkCmdBeginRendering(cmd, &ri);
         DRAW(mode == 1 ? pipe_a_less : pipe_a, 0.5f, 0, 0, hx, h);
         if (mode == 2) {
            VkClearAttachment ca[2] = {
               {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .colorAttachment = 1,
                .clearValue = {.color = {.float32 = {16.0f / 255.0f, 128.0f / 255.0f,
                                                     240.0f / 255.0f, 64.0f / 255.0f}}}},
               {.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT,
                .clearValue = {.depthStencil = {0.25f, 0}}}};
            VkClearRect cr = {.rect = {{(int32_t)hx, 0}, {w - hx, hy}}, .baseArrayLayer = 0,
                              .layerCount = 1};
            vkCmdClearAttachments(cmd, 2, ca, 1, &cr);
         }
         vkCmdEndRendering(cmd);
      } else if (mode == 3) {
         vkCmdBeginRendering(cmd, &ri);
         DRAW(pipe_ab, 0.75f, 0, 0, hx, h);
         vkCmdEndRendering(cmd);
      } else if (mode == 7 || mode == 8) {
         VkRenderingInfo r2 = ri;
         if (mode == 7)
            r2.renderArea = (VkRect2D){{0, 0}, {hx, h}};
         vkCmdBeginRendering(cmd, &r2);
         DRAW(pipe_a, 0.5f, 0, 0, hx, hy);
         vkCmdEndRendering(cmd);
      } else if (mode == 4) {
         /* Same attachments and renderArea in both parts. */
         ri.flags = VK_RENDERING_SUSPENDING_BIT;
         vkCmdBeginRendering(cmd, &ri);
         DRAW(pipe_a, 0.5f, 0, 0, hx, h);
         vkCmdEndRendering(cmd);
         ri.flags = VK_RENDERING_RESUMING_BIT;
         vkCmdBeginRendering(cmd, &ri);
         DRAW(pipe_ab, 0.75f, 0, hy, hx, h);
         vkCmdEndRendering(cmd);
      }

      /* Copy out. */
      if (!bench) {
      VkImageMemoryBarrier to_copy[3];
      for (int i = 0; i < 3; i++)
         to_copy[i] = (VkImageMemoryBarrier){.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
            .srcAccessMask = i == 2 ? VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT
                                    : VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
            .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT,
            .oldLayout = i == 2 ? depth_layout : color_layout,
            .newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = images[i],
            .subresourceRange = {aspects[i], 0, 1, 0, 1}};
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                           VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 3, to_copy);
      for (int i = 0; i < 3; i++) {
         VkBufferImageCopy region = {.bufferOffset = image_bytes * i,
            .imageSubresource = {aspects[i], 0, 0, 1}, .imageExtent = {w, h, 1}};
         vkCmdCopyImageToBuffer(cmd, images[i], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback,
                                1, &region);
      }
      VkMemoryBarrier to_host = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
         .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                           0, 1, &to_host, 0, NULL, 0, NULL);
      }
      CHECK(vkEndCommandBuffer(cmd));

      CHECK(vkResetFences(device, 1, &fence));
      VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1,
         .pCommandBuffers = &cmd};
      CHECK(vkQueueSubmit(queue, 1, &si, fence));
      CHECK(vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_C(30000000000)));
      if (bench)
         continue;

      /* Host prediction. Pass 1 leaves A = fA, B = fB, Z = fZ everywhere. */
      uint64_t ba = 0, bb = 0, bz = 0;
      for (uint32_t y = 0; y < h; y++)
         for (uint32_t x = 0; x < w; x++) {
            const size_t i = (size_t)y * w + x;
            const uint32_t n = zn(x, y, k);
            const int left = x < hx;
            uint32_t ea = hf(x, y, k, SALT_FA), eb = hf(x, y, k, SALT_FB);
            uint32_t ez = fbits((float)(2 * n + 1) / 512.0f);
            switch (mode) {
            case 0:
            case 2:
               if (left)
                  ea = hf(x, y, k, SALT_GA);
               if (mode == 2 && !left && y < hy) {
                  eb = CLEAR_WORD;
                  ez = fbits(0.25f);
               }
               break;
            case 1:
               /* depth 0.5 < fZ  <=>  2n + 1 > 256 */
               if (left && 2 * n + 1 > 256)
                  ea = hf(x, y, k, SALT_GA);
               break;
            case 3:
               if (left) {
                  ea = hf(x, y, k, SALT_HA);
                  eb = hf(x, y, k, SALT_HB);
                  ez = fbits(0.75f);
               }
               break;
            case 5:
            case 6:
               ea = CLEAR_WORD;
               break;
            case 7:
            case 8:
               ea = left && y < hy ? hf(x, y, k, SALT_GA) : CLEAR_WORD;
               break;
            default: /* 4 */
               if (left)
                  ea = hf(x, y, k, SALT_GA);
               if (left && y >= hy) {
                  ea = hf(x, y, k, SALT_HA);
                  eb = hf(x, y, k, SALT_HB);
                  ez = fbits(0.75f);
               }
               break;
            }
            if (got_a[i] != ea) { ba++; MISMATCH("A", x, y, got_a[i], ea); }
            if (got_b[i] != eb) { bb++; MISMATCH("B", x, y, got_b[i], eb); }
            if (got_z[i] != ez) { bz++; MISMATCH("Z", x, y, got_z[i], ez); }
         }
      if ((ba || bb || bz) && first_bad < 0)
         first_bad = k;
      bad_a += ba; bad_b += bb; bad_z += bz;
   }
   printf("UNATT_RESULT mode=%u iters=%u bad_a=%llu bad_b=%llu bad_z=%llu first_bad=%ld\n", mode,
          iters, (unsigned long long)bad_a, (unsigned long long)bad_b,
          (unsigned long long)bad_z, first_bad);
   return bad_a || bad_b || bad_z;
}
