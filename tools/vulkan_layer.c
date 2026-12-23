/* Vertex shaders that choose the layer: gl_Layer and gl_ViewportIndex written without a geometry shader
 * (VK_EXT_shader_viewport_index_layer, or the Vulkan 1.2 feature shaderOutputLayer when the extension is not listed).
 * This is how Unreal Engine fills a 32x32x32 colour lookup table: one instanced draw, one instance per slice.
 *
 * usage: vulkan_layer <driver.so> [programs=50] [seed=1]
 * A program renders 1 to 4 instanced draws into a 2D array image, or a 3D image seen as a 2D array. Instance i goes to
 * layer (i * mul + add) % layers; the colour (R32_UINT) is a hash of the draw, the instance and the pixel. The CPU works out
 * every pixel of every layer. Prints the first wrong pixels of a program and LAYER_RESULT programs=<n> bad=<n>.
 */
#define _POSIX_C_SOURCE 200809L
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
#include <dlfcn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "layer_spv.h"

#define CHECK(call) do { VkResult r_ = (call); if (r_ != VK_SUCCESS) { \
   fprintf(stderr, "%s failed: %d\n", #call, r_); exit(1); } } while (0)
#define FUNCS(F) \
   F(vkGetDeviceQueue) F(vkCreateBuffer) F(vkGetBufferMemoryRequirements) F(vkAllocateMemory) F(vkBindBufferMemory) \
   F(vkMapMemory) F(vkCreateImage) F(vkGetImageMemoryRequirements) F(vkBindImageMemory) F(vkCreateImageView) \
   F(vkDestroyImage) F(vkDestroyImageView) F(vkFreeMemory) \
   F(vkCreateCommandPool) F(vkAllocateCommandBuffers) F(vkBeginCommandBuffer) F(vkEndCommandBuffer) \
   F(vkCmdPipelineBarrier) F(vkCmdBeginRendering) F(vkCmdEndRendering) F(vkCmdCopyImageToBuffer) \
   F(vkQueueSubmit) F(vkQueueWaitIdle) F(vkCreateShaderModule) F(vkCreateGraphicsPipelines) \
   F(vkCreatePipelineLayout) F(vkCmdBindPipeline) F(vkCmdBindIndexBuffer) F(vkCmdDraw) F(vkCmdDrawIndexed) \
   F(vkCmdPushConstants) F(vkCmdSetViewport) F(vkCmdSetScissor)
#define F(n) static PFN_##n n;
FUNCS(F)
#undef F

#define MAX_SIZE 96
#define MAX_LAYERS 32
#define HOST_BYTES (MAX_SIZE * MAX_SIZE * MAX_LAYERS * 4u)

static VkDevice device;
static VkPhysicalDeviceMemoryProperties mp;
static uint32_t rng;
static uint32_t rnd(uint32_t n) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return n ? rng % n : rng; }

/* Must be the same as P in fixtures/layer/layer.vert. */
typedef struct { uint32_t id, mul, add, layers, flags, vbase; float x0, y0, x1, y1; } Push;
#define F_INDEXED 1u
#define F_QUAD 2u

static uint32_t type_of(uint32_t bits, VkMemoryPropertyFlags want)
{
   for (uint32_t t = 0; t < mp.memoryTypeCount; t++)
      if ((bits & (1u << t)) && (mp.memoryTypes[t].propertyFlags & want) == want) return t;
   fprintf(stderr, "no memory type\n");
   exit(1);
}
static VkBuffer buffer(VkDeviceSize size, void **map)
{
   VkBufferCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size,
      .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT};
   VkBuffer b;
   VkMemoryRequirements mr;
   VkDeviceMemory m;
   CHECK(vkCreateBuffer(device, &ci, NULL, &b));
   vkGetBufferMemoryRequirements(device, b, &mr);
   VkMemoryAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex =
      type_of(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
   CHECK(vkAllocateMemory(device, &ai, NULL, &m));
   CHECK(vkBindBufferMemory(device, b, m, 0));
   CHECK(vkMapMemory(device, m, 0, VK_WHOLE_SIZE, 0, map));
   return b;
}
static VkShaderModule module(const uint32_t *code, size_t size)
{
   VkShaderModuleCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = size, .pCode = code};
   VkShaderModule m;
   CHECK(vkCreateShaderModule(device, &ci, NULL, &m));
   return m;
}

/* The same table as in vulkan_layer-build.sh. */
static const struct { const char *name; const uint32_t *vs; size_t vs_size; const uint32_t *fs; size_t fs_size; bool ext_only, layer0, read_lv; } variants[] = {
#define V(n, vs, fs, e, l0, r) {n, vs##_spv, sizeof(vs##_spv), fs##_spv, sizeof(fs##_spv), e, l0, r}
   V("a: gl_Layer", a, fs, false, false, false),
   V("b: gl_Layer, gl_ViewportIndex", b, fs, true, false, false),
   V("c: gl_ViewportIndex only", c, fs, true, true, false),
   V("d: b, fragment reads both", b, fsd, true, false, true),
};
#define VARIANTS (sizeof(variants) / sizeof(variants[0]))

static uint32_t mix(uint32_t h, uint32_t v) { return (h ^ v) * 0x01000193u; }

int main(int argc, char **argv)
{
   void *library = argc > 1 ? dlopen(argv[1], RTLD_NOW | RTLD_LOCAL) : NULL;
   if (!library) { fprintf(stderr, "usage: %s driver.so [programs] [seed] (%s)\n", argv[0], argc > 1 ? dlerror() : ""); return 2; }
   const uint32_t programs = argc > 2 ? strtoul(argv[2], NULL, 0) : 50, seed = argc > 3 ? strtoul(argv[3], NULL, 0) : 1;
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
   VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "g2_layer", .apiVersion = VK_API_VERSION_1_3};
   VkInstanceCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
   VkInstance instance;
   CHECK(create(&ici, NULL, &instance));
#define I(n) PFN_##n n = (PFN_##n)get(instance, #n)
   I(vkEnumeratePhysicalDevices); I(vkGetPhysicalDeviceMemoryProperties); I(vkCreateDevice); I(vkGetDeviceProcAddr);
   I(vkGetPhysicalDeviceFeatures2); I(vkEnumerateDeviceExtensionProperties); I(vkGetPhysicalDeviceImageFormatProperties);
   uint32_t n = 1;
   VkPhysicalDevice physical;
   VkResult en = vkEnumeratePhysicalDevices(instance, &n, &physical);
   if (en != VK_SUCCESS && en != VK_INCOMPLETE) return 1;
   vkGetPhysicalDeviceMemoryProperties(physical, &mp);

   uint32_t next = 0;
   CHECK(vkEnumerateDeviceExtensionProperties(physical, NULL, &next, NULL));
   VkExtensionProperties *ep = calloc(next + 1, sizeof(*ep));
   CHECK(vkEnumerateDeviceExtensionProperties(physical, NULL, &next, ep));
   bool ext = false;
   for (uint32_t i = 0; i < next; i++) ext |= !strcmp(ep[i].extensionName, VK_EXT_SHADER_VIEWPORT_INDEX_LAYER_EXTENSION_NAME);
   VkPhysicalDeviceVulkan13Features v13 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
   VkPhysicalDeviceVulkan12Features v12 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, .pNext = &v13};
   VkPhysicalDeviceFeatures2 features = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &v12};
   vkGetPhysicalDeviceFeatures2(physical, &features);
   /* A fragment shader that reads gl_Layer and gl_ViewportIndex needs the Geometry and MultiViewport capabilities. */
   const bool frag_lv = features.features.geometryShader && features.features.multiViewport;
   VkImageFormatProperties ifp;
   const bool have3d = vkGetPhysicalDeviceImageFormatProperties(physical, VK_FORMAT_R32_UINT, VK_IMAGE_TYPE_3D, VK_IMAGE_TILING_OPTIMAL,
      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_CREATE_2D_ARRAY_COMPATIBLE_BIT, &ifp) == VK_SUCCESS &&
      ifp.maxExtent.depth >= MAX_LAYERS && ifp.maxExtent.width >= MAX_SIZE;
   printf("%s listed %d, shaderOutputLayer %d, shaderOutputViewportIndex %d, geometryShader %d, multiViewport %d, 3D as 2D array %d\n",
          VK_EXT_SHADER_VIEWPORT_INDEX_LAYER_EXTENSION_NAME, ext, v12.shaderOutputLayer, v12.shaderOutputViewportIndex,
          features.features.geometryShader, features.features.multiViewport, have3d);
   if (!ext && !v12.shaderOutputLayer) { printf("LAYER_RESULT programs=0 bad=0 (no way to write gl_Layer)\n"); return 1; }

   float prio = 1.0f;
   VkDeviceQueueCreateInfo qi = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &prio};
   const char *exts[1] = {VK_EXT_SHADER_VIEWPORT_INDEX_LAYER_EXTENSION_NAME};
   VkPhysicalDeviceVulkan13Features want13 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .dynamicRendering = VK_TRUE};
   VkPhysicalDeviceVulkan12Features want12 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, .pNext = &want13, .shaderOutputLayer = !ext};
   VkPhysicalDeviceFeatures2 want = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &want12,
      .features = {.geometryShader = ext && frag_lv, .multiViewport = ext && frag_lv}};
   VkDeviceCreateInfo di = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &want, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi,
      .enabledExtensionCount = ext, .ppEnabledExtensionNames = exts};
   CHECK(vkCreateDevice(physical, &di, NULL, &device));
#define F(f) f = (PFN_##f)vkGetDeviceProcAddr(device, #f);
   FUNCS(F)
#undef F
   if (!vkCmdBeginRendering) { fprintf(stderr, "functions missing\n"); return 1; }
   VkQueue queue;
   vkGetDeviceQueue(device, 0, 0, &queue);
   VkCommandPool cp;
   VkCommandPoolCreateInfo cpi = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};
   CHECK(vkCreateCommandPool(device, &cpi, NULL, &cp));
   VkCommandBuffer cmd;
   VkCommandBufferAllocateInfo cai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1};
   CHECK(vkAllocateCommandBuffers(device, &cai, &cmd));

   uint32_t *ib_map, *back_map;
   VkBuffer ib = buffer(4096, (void **)&ib_map), back = buffer(HOST_BYTES, (void **)&back_map);
   const uint32_t indices[6] = {0, 1, 2, 2, 1, 3};
   memcpy(ib_map, indices, sizeof(indices));

   const VkFormat format = VK_FORMAT_R32_UINT;
   VkPushConstantRange pr = {VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Push)};
   VkPipelineLayoutCreateInfo pli = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .pushConstantRangeCount = 1, .pPushConstantRanges = &pr};
   VkPipelineLayout layout;
   CHECK(vkCreatePipelineLayout(device, &pli, NULL, &layout));
   VkPipeline pipes[VARIANTS];
   uint32_t usable[VARIANTS], nu = 0;
   for (uint32_t v = 0; v < VARIANTS; v++) {
      if (variants[v].ext_only && !ext) continue;
      if (variants[v].read_lv && !frag_lv) { printf("variant %s skipped: no geometryShader and multiViewport\n", variants[v].name); continue; }
      /* Without the extension the layer-only shader is the one compiled for SPIR-V 1.5 (ShaderLayer). */
      const uint32_t *vcode = ext ? variants[v].vs : a12_spv;
      const size_t vsize = ext ? variants[v].vs_size : sizeof(a12_spv);
      VkPipelineShaderStageCreateInfo st[2] = {
         {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = module(vcode, vsize), .pName = "main"},
         {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
          .module = module(variants[v].fs, variants[v].fs_size), .pName = "main"}};
      VkPipelineVertexInputStateCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
      VkPipelineInputAssemblyStateCreateInfo ia = {.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
      VkPipelineViewportStateCreateInfo vp = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .scissorCount = 1};
      VkPipelineRasterizationStateCreateInfo rs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .cullMode = VK_CULL_MODE_NONE, .lineWidth = 1.0f};
      VkPipelineMultisampleStateCreateInfo ms = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
      VkPipelineColorBlendAttachmentState ba = {.colorWriteMask = 0xf};
      VkPipelineColorBlendStateCreateInfo cb = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &ba};
      const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
      VkPipelineDynamicStateCreateInfo dsi = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = 2, .pDynamicStates = dyn};
      VkPipelineRenderingCreateInfo ri = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = &format};
      VkGraphicsPipelineCreateInfo gi = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .pNext = &ri, .stageCount = 2, .pStages = st,
         .pVertexInputState = &vi, .pInputAssemblyState = &ia, .pViewportState = &vp, .pRasterizationState = &rs, .pMultisampleState = &ms,
         .pColorBlendState = &cb, .pDynamicState = &dsi, .layout = layout};
      CHECK(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &gi, NULL, &pipes[v]));
      usable[nu++] = v;
   }

   static uint32_t want_px[MAX_SIZE * MAX_SIZE * MAX_LAYERS];
   uint32_t bad_programs = 0;
   for (uint32_t prog = 0; prog < programs; prog++) {
      rng = (seed + prog) * 2654435761u | 1u;
      for (int i = 0; i < 8; i++) rnd(0);
      const uint32_t var = usable[rnd(nu)];
      const bool three_d = have3d && rnd(2);
      const uint32_t size = 8 + rnd(MAX_SIZE - 7), layers = three_d ? 2 + rnd(31) : 1 + rnd(16);
      const uint32_t clear = 0xc1ea0000u | (rnd(0) & 0xfffeu); /* even, a hash has the low bit set */

      VkImageCreateInfo ii = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = three_d ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D,
         .flags = three_d ? VK_IMAGE_CREATE_2D_ARRAY_COMPATIBLE_BIT : 0, .format = format, .extent = {size, size, three_d ? layers : 1},
         .mipLevels = 1, .arrayLayers = three_d ? 1 : layers, .samples = VK_SAMPLE_COUNT_1_BIT, .tiling = VK_IMAGE_TILING_OPTIMAL,
         .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
      VkImage image;
      CHECK(vkCreateImage(device, &ii, NULL, &image));
      VkMemoryRequirements mr;
      vkGetImageMemoryRequirements(device, image, &mr);
      VkMemoryAllocateInfo mai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size,
         .memoryTypeIndex = type_of(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
      VkDeviceMemory im;
      CHECK(vkAllocateMemory(device, &mai, NULL, &im));
      CHECK(vkBindImageMemory(device, image, im, 0));
      VkImageViewCreateInfo ivi = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = image, .viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY,
         .format = format, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, layers}};
      VkImageView view;
      CHECK(vkCreateImageView(device, &ivi, NULL, &view));

      for (uint32_t i = 0; i < size * size * layers; i++) want_px[i] = clear;
      VkCommandBufferBeginInfo bi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
      CHECK(vkBeginCommandBuffer(cmd, &bi));
      VkImageMemoryBarrier ib0 = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
         .newLayout = VK_IMAGE_LAYOUT_GENERAL, .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
         .image = image, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS}};
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, NULL, 0, NULL, 1, &ib0);
      VkRenderingAttachmentInfo ra = {.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = view, .imageLayout = VK_IMAGE_LAYOUT_GENERAL,
         .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .clearValue.color.uint32 = {clear}};
      VkRenderingInfo rinfo = {.sType = VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = {{0, 0}, {size, size}}, .layerCount = layers,
         .colorAttachmentCount = 1, .pColorAttachments = &ra};
      vkCmdBeginRendering(cmd, &rinfo);
      const VkViewport vpt = {0, 0, size, size, 0, 1};
      const VkRect2D sc = {{0, 0}, {size, size}};
      vkCmdSetViewport(cmd, 0, 1, &vpt);
      vkCmdSetScissor(cmd, 0, 1, &sc);
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipes[var]);
      vkCmdBindIndexBuffer(cmd, ib, 0, VK_INDEX_TYPE_UINT32);

      const uint32_t draws = 1 + rnd(4);
      for (uint32_t d = 0; d < draws; d++) {
         const bool quad = rnd(2), indexed = rnd(2);
         uint32_t px0 = 0, py0 = 0, px1 = size, py1 = size;
         if (quad) { px0 = rnd(size); py0 = rnd(size); px1 = px0 + 1 + rnd(size - px0); py1 = py0 + 1 + rnd(size - py0); }
         Push pc = {.id = rnd(0), .mul = rnd(3) == 0 ? 1 : rnd(8), .add = rnd(40), .layers = layers,
            .flags = (indexed ? F_INDEXED : 0) | (quad ? F_QUAD : 0), .vbase = indexed && rnd(3) == 0 ? rnd(100) : 0,
            .x0 = px0 * 2.0f / size - 1.0f, .y0 = py0 * 2.0f / size - 1.0f, .x1 = px1 * 2.0f / size - 1.0f, .y1 = py1 * 2.0f / size - 1.0f};
         const uint32_t instances = 1 + rnd(layers + 8), first = rnd(3) == 0 ? rnd(5) : 0, count = quad ? 6 : 3;
         vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), &pc);
         if (indexed) vkCmdDrawIndexed(cmd, count, instances, 0, (int32_t)pc.vbase, first);
         else vkCmdDraw(cmd, count, instances, 0, first);

         for (uint32_t i = 0; i < instances; i++) {
            const uint32_t inst = first + i, layer = variants[var].layer0 ? 0 : (inst * pc.mul + pc.add) % layers;
            for (uint32_t y = py0; y < py1; y++)
               for (uint32_t x = px0; x < px1; x++) {
                  uint32_t h = mix(mix(mix(mix(0x811c9dc5u, pc.id), inst), x), y);
                  if (variants[var].read_lv) h = mix(mix(h, layer), 7u);
                  want_px[(layer * size + y) * size + x] = h | 1u;
               }
         }
      }
      vkCmdEndRendering(cmd);
      VkMemoryBarrier mb = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT};
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
      VkBufferImageCopy rc = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, three_d ? 1 : layers}, .imageExtent = {size, size, three_d ? layers : 1}};
      vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_GENERAL, back, 1, &rc);
      mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
      mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
      CHECK(vkEndCommandBuffer(cmd));
      VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd};
      CHECK(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
      CHECK(vkQueueWaitIdle(queue));

      uint32_t wrong = 0;
      for (uint32_t i = 0; i < size * size * layers; i++) {
         if (back_map[i] == want_px[i]) continue;
         if (wrong++ < 5)
            printf("seed %u: layer %u pixel (%u,%u) is %08x, not %08x\n", seed + prog, i / (size * size), i % size, i / size % size, back_map[i], want_px[i]);
      }
      if (wrong) {
         bad_programs++;
         printf("seed %u: %u wrong of %u (variant %s, %s %ux%ux%u, %u draws)\n", seed + prog, wrong, size * size * layers, variants[var].name,
                three_d ? "3D" : "2D array", size, size, layers, draws);
      }
      vkDestroyImageView(device, view, NULL);
      vkDestroyImage(device, image, NULL);
      vkFreeMemory(device, im, NULL);
   }
   printf("LAYER_RESULT programs=%u bad=%u\n", programs, bad_programs);
   return bad_programs != 0;
}
