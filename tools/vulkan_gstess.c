/* Do geometry and tessellation shaders (PANVK_G2_GS, PANVK_G2_TESS) draw what the vendor's driver draws?
 *
 * usage: vulkan_gstess <driver.so> <out file> [case]     draws every pipeline with every kind of draw, writes the pixels
 *        vulkan_gstess cmp <a> <b>                       says how many pixels differ
 * A case is <pipeline>-<draw>: direct, instanced (three instances, a first vertex and instance), indexed (16 bits,
 * an offset, a restart for strips), indirect, multi (three of them), count (two of three by the count buffer), and
 * many (300 small draws, more than the queues can keep apart by counting). Triangles that tessellation or a geometry
 * shader makes are culled by their facing where the pipeline says so. Shaders: fixtures/gstess/gstess.glsl.
 * Pixels on edges may go either way; more than that is a bug. What a geometry shader stored must be the same.
 */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
#include <dlfcn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gstess_spv.h"

#define CHECK(call) do { VkResult r_ = (call); if (r_ != VK_SUCCESS) { \
   fprintf(stderr, "%s failed: %d\n", #call, r_); exit(1); } } while (0)
#define FUNCS(F) F(vkGetDeviceQueue) F(vkCreateBuffer) F(vkGetBufferMemoryRequirements) F(vkAllocateMemory) \
   F(vkBindBufferMemory) F(vkMapMemory) F(vkCreateImage) F(vkGetImageMemoryRequirements) F(vkBindImageMemory) \
   F(vkCreateImageView) F(vkCreateRenderPass) F(vkCreateFramebuffer) F(vkCreateShaderModule) \
   F(vkCreatePipelineLayout) F(vkCreateGraphicsPipelines) F(vkCreateDescriptorSetLayout) F(vkCreateDescriptorPool) \
   F(vkAllocateDescriptorSets) F(vkUpdateDescriptorSets) F(vkCreateCommandPool) F(vkAllocateCommandBuffers) \
   F(vkBeginCommandBuffer) F(vkEndCommandBuffer) F(vkCmdPipelineBarrier) F(vkCmdBeginRenderPass) \
   F(vkCmdEndRenderPass) F(vkCmdBindPipeline) F(vkCmdPushConstants) F(vkCmdBindDescriptorSets) \
   F(vkCmdBindVertexBuffers) F(vkCmdBindIndexBuffer) F(vkCmdDraw) F(vkCmdDrawIndexed) F(vkCmdDrawIndirect) \
   F(vkCmdDrawIndirectCount) F(vkCmdCopyImageToBuffer) F(vkCreateFence) F(vkResetFences) F(vkWaitForFences) \
   F(vkQueueSubmit)
#define F(n) static PFN_##n n;
FUNCS(F)
#undef F

#define W 256
#define PIXELS (W * W * 4)
#define INSTANCE 4096 /* in the input buffer; the vertices are at 0 */
#define INDEX 8192
#define DRAWS 12288
#define COUNT 12800
struct head { char name[56]; uint32_t n, sum; };

static VkDevice dev;
static VkPhysicalDeviceMemoryProperties mp;
static VkPipelineLayout layout;
static VkRenderPass rp;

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

struct code { const uint32_t *words; size_t size; };
#define C(n) {n##_spv, sizeof(n##_spv)}
#define NONE {NULL, 0}
static const struct pipe {
   const char *name;
   struct code tcs, tes, gs;
   VkPrimitiveTopology topology;
   int patch, k, mode; /* k, mode: see the vertex shader */
   VkCullModeFlags cull;
   VkFrontFace front;
   bool lower_left;
} pipes[] = {
#define LIST(t) VK_PRIMITIVE_TOPOLOGY_##t
#define CCW VK_FRONT_FACE_COUNTER_CLOCKWISE
#define CW VK_FRONT_FACE_CLOCKWISE
#define BACK VK_CULL_MODE_BACK_BIT
   {"plain", NONE, NONE, NONE, LIST(TRIANGLE_LIST), 0, 3, 0, 0, CCW, false},
   {"gs-strip", NONE, NONE, C(gs_strip), LIST(POINT_LIST), 0, 1, 0, 0, CCW, false},
   {"gs-strip-back", NONE, NONE, C(gs_strip), LIST(POINT_LIST), 0, 1, 0, BACK, CCW, false},
   {"gs-strip-front", NONE, NONE, C(gs_strip), LIST(POINT_LIST), 0, 1, 0, VK_CULL_MODE_FRONT_BIT, CCW, false},
   {"gs-dynamic", NONE, NONE, C(gs_dynamic), LIST(TRIANGLE_LIST), 0, 3, 0, 0, CCW, false},
   {"gs-dynamic-strip", NONE, NONE, C(gs_dynamic), LIST(TRIANGLE_STRIP), 0, 3, 1, 0, CCW, false},
   {"gs-dynamic-fan", NONE, NONE, C(gs_dynamic), LIST(TRIANGLE_FAN), 0, 3, 2, 0, CCW, false},
   {"gs-store", NONE, NONE, C(gs_store), LIST(TRIANGLE_LIST), 0, 3, 0, 0, CCW, false},
   {"gs-store-strip", NONE, NONE, C(gs_store), LIST(TRIANGLE_STRIP), 0, 3, 1, BACK, CW, false},
   {"gs-adj", NONE, NONE, C(gs_adj), LIST(LINE_STRIP_WITH_ADJACENCY), 0, 4, 1, 0, CCW, false},
   {"tess-tri", C(tcs_tri), C(tes_tri), NONE, LIST(PATCH_LIST), 3, 3, 0, 0, CCW, false},
   {"tess-tri-back", C(tcs_tri), C(tes_tri), NONE, LIST(PATCH_LIST), 3, 3, 0, BACK, CCW, false},
   {"tess-tri-back-cw", C(tcs_tri), C(tes_tri), NONE, LIST(PATCH_LIST), 3, 3, 0, BACK, CW, false},
   {"tess-tri-back-ll", C(tcs_tri), C(tes_tri), NONE, LIST(PATCH_LIST), 3, 3, 0, BACK, CCW, true},
   {"tess-quad", C(tcs_quad), C(tes_quad), NONE, LIST(PATCH_LIST), 4, 4, 0, 0, CCW, false},
   {"tess-quad-back", C(tcs_quad), C(tes_quad), NONE, LIST(PATCH_LIST), 4, 4, 0, BACK, CCW, false},
   {"tess-line", C(tcs_line), C(tes_line), NONE, LIST(PATCH_LIST), 5, 5, 0, 0, CCW, false},
   {"tess-tri-points", C(tcs_tri), C(tes_tpt), NONE, LIST(PATCH_LIST), 3, 3, 0, 0, CCW, false},
   {"tess-quad-points", C(tcs_quad), C(tes_qpt), NONE, LIST(PATCH_LIST), 4, 4, 0, 0, CCW, false},
   {"tess-tri-gs", C(tcs_tri), C(tes_tri), C(gs_dynamic), LIST(PATCH_LIST), 3, 3, 0, 0, CCW, false},
   {"tess-tri-gs-back", C(tcs_tri), C(tes_tri), C(gs_store), LIST(PATCH_LIST), 3, 3, 0, BACK, CCW, false},
   {"tess-quad-gs", C(tcs_quad), C(tes_quad), C(gs_store), LIST(PATCH_LIST), 4, 4, 0, BACK, CCW, true},
   {"tess-points-gs", C(tcs_tri), C(tes_tpt), C(gs_strip), LIST(PATCH_LIST), 3, 3, 0, 0, CCW, false},
};
#define PIPES (sizeof(pipes) / sizeof(pipes[0]))
static const char *const kinds[] = {"direct", "instanced", "indexed", "indirect", "multi", "count", "many"};
#define KINDS (sizeof(kinds) / sizeof(kinds[0]))

static VkShaderModule
module(const struct code *c)
{
   VkShaderModuleCreateInfo mi = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = c->size,
                                  .pCode = c->words};
   VkShaderModule m;
   CHECK(vkCreateShaderModule(dev, &mi, NULL, &m));
   return m;
}

static VkPipeline
make(const struct pipe *p)
{
   const struct code vs = C(vs), fs = C(fs);
   const struct { VkShaderStageFlagBits bit; const struct code *c; } in[] = {
      {VK_SHADER_STAGE_VERTEX_BIT, &vs}, {VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT, &p->tcs},
      {VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT, &p->tes}, {VK_SHADER_STAGE_GEOMETRY_BIT, &p->gs},
      {VK_SHADER_STAGE_FRAGMENT_BIT, &fs}};
   VkPipelineShaderStageCreateInfo stages[5] = {0};
   uint32_t n = 0;
   for (uint32_t i = 0; i < 5; i++)
      if (in[i].c->words)
         stages[n++] = (VkPipelineShaderStageCreateInfo){.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = in[i].bit, .module = module(in[i].c), .pName = "main"};
   const VkVertexInputBindingDescription vb[] = {{0, 16, VK_VERTEX_INPUT_RATE_VERTEX},
                                                 {1, 16, VK_VERTEX_INPUT_RATE_INSTANCE}};
   const VkVertexInputAttributeDescription va[] = {{0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0},
                                                   {1, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0}};
   const VkPipelineVertexInputStateCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
      .vertexBindingDescriptionCount = 2, .pVertexBindingDescriptions = vb,
      .vertexAttributeDescriptionCount = 2, .pVertexAttributeDescriptions = va};
   const VkPipelineInputAssemblyStateCreateInfo ia = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = p->topology,
      .primitiveRestartEnable = p->mode != 0};
   const VkPipelineTessellationDomainOriginStateCreateInfo origin = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_DOMAIN_ORIGIN_STATE_CREATE_INFO,
      .domainOrigin = p->lower_left ? VK_TESSELLATION_DOMAIN_ORIGIN_LOWER_LEFT : VK_TESSELLATION_DOMAIN_ORIGIN_UPPER_LEFT};
   const VkPipelineTessellationStateCreateInfo ts = {.sType = VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_STATE_CREATE_INFO,
      .pNext = &origin, .patchControlPoints = p->patch};
   const VkViewport view = {0, 0, W, W, 0, 1};
   const VkRect2D scissor = {{0, 0}, {W, W}};
   const VkPipelineViewportStateCreateInfo vp = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
      .viewportCount = 1, .pViewports = &view, .scissorCount = 1, .pScissors = &scissor};
   const VkPipelineRasterizationStateCreateInfo rs = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .cullMode = p->cull, .frontFace = p->front,
      .lineWidth = 1};
   const VkPipelineMultisampleStateCreateInfo ms = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
      .rasterizationSamples = 1};
   const VkPipelineColorBlendAttachmentState att = {.colorWriteMask = 0xf};
   const VkPipelineColorBlendStateCreateInfo cb = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
      .attachmentCount = 1, .pAttachments = &att};
   const VkGraphicsPipelineCreateInfo gi = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .stageCount = n,
      .pStages = stages, .pVertexInputState = &vi, .pInputAssemblyState = &ia,
      .pTessellationState = p->patch ? &ts : NULL, .pViewportState = &vp, .pRasterizationState = &rs,
      .pMultisampleState = &ms, .pColorBlendState = &cb, .layout = layout, .renderPass = rp};
   VkPipeline pipeline;
   CHECK(vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &gi, NULL, &pipeline));
   return pipeline;
}

static void
draw(VkCommandBuffer c, const struct pipe *p, uint32_t kind, VkBuffer in)
{
   const uint32_t k = p->mode ? 1 : p->k, all = p->mode ? 16 : 16 * k;
   switch (kind) {
   case 0: vkCmdDraw(c, all, 1, 0, 0); break;
   case 1: vkCmdDraw(c, all - 4 * k + k - 1, 3, 4 * k, 1); break; /* the last one is not whole */
   case 2:
      vkCmdBindIndexBuffer(c, in, INDEX, VK_INDEX_TYPE_UINT16);
      vkCmdDrawIndexed(c, 12 * k, 2, 2 * k, k, 0);
      break;
   case 3: vkCmdDrawIndirect(c, in, DRAWS, 1, 32); break;
   case 4: vkCmdDrawIndirect(c, in, DRAWS, 3, 32); break;
   case 5: vkCmdDrawIndirectCount(c, in, DRAWS, in, COUNT, 3, 32); break;
   default:
      for (uint32_t i = 0; i < 300; i++)
         vkCmdDraw(c, p->mode ? 4 : k, 1, i % 12 * k, i / 12 % 4);
   }
}

static int
compare(const char *pa, const char *pb)
{
   FILE *a = fopen(pa, "rb"), *b = fopen(pb, "rb");
   static uint8_t x[PIXELS], y[PIXELS];
   struct head ha, hb;
   uint32_t cases = 0, bad = 0;
   if (!a || !b)
      return 2;
   while (fread(&ha, sizeof(ha), 1, a) == 1 && fread(&hb, sizeof(hb), 1, b) == 1) {
      if (fread(x, PIXELS, 1, a) != 1 || fread(y, PIXELS, 1, b) != 1 || strcmp(ha.name, hb.name))
         return 2;
      uint32_t diff = 0, drawn[2] = {0}, cover = 0, most = 0;
      for (uint32_t i = 0; i < PIXELS; i += 4) {
         uint32_t d = 0;
         for (uint32_t j = 0; j < 3; j++)
            d = abs(x[i + j] - y[i + j]) > (int)d ? (uint32_t)abs(x[i + j] - y[i + j]) : d;
         drawn[0] += x[i + 3] != 0;
         drawn[1] += y[i + 3] != 0;
         cover += (x[i + 3] != 0) != (y[i + 3] != 0);
         diff += d > 2;
         most = d > most ? d : most;
      }
      const bool wrong = cover * 100 > drawn[0] || diff * 50 > drawn[0] || ha.n != hb.n || ha.sum != hb.sum;
      printf("%s %-28s drawn %5u %5u, only one %4u, colour %4u (most %3u), stored %u/%u %u/%u\n", wrong ? "BAD" : "ok ",
             ha.name, drawn[0], drawn[1], cover, diff, most, ha.n, ha.sum, hb.n, hb.sum);
      cases++;
      bad += wrong;
   }
   printf("GSTESS_RESULT bad=%u/%u\n", bad, cases);
   return bad != 0;
}

int
main(int argc, char **argv)
{
   setvbuf(stdout, NULL, _IOLBF, 0);
   if (argc == 4 && !strcmp(argv[1], "cmp"))
      return compare(argv[2], argv[3]);
   void *library = argc > 2 ? dlopen(argv[1], RTLD_NOW | RTLD_LOCAL) : NULL;
   if (!library) { fprintf(stderr, "usage: %s driver.so out (%s)\n", argv[0], argc > 2 ? dlerror() : ""); return 2; }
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
   const VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "g2_gstess",
                                  .apiVersion = VK_API_VERSION_1_2};
   const VkInstanceCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
   VkInstance instance;
   CHECK(create(&ici, NULL, &instance));
#define I(n) PFN_##n n = (PFN_##n)get(instance, #n)
   I(vkEnumeratePhysicalDevices); I(vkGetPhysicalDeviceMemoryProperties); I(vkGetPhysicalDeviceFeatures2);
   I(vkCreateDevice); I(vkGetDeviceProcAddr);
   uint32_t n = 1;
   VkPhysicalDevice phys;
   const VkResult en = vkEnumeratePhysicalDevices(instance, &n, &phys);
   if (en != VK_SUCCESS && en != VK_INCOMPLETE) return 1;
   vkGetPhysicalDeviceMemoryProperties(phys, &mp);
   VkPhysicalDeviceVulkan12Features have12 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
   VkPhysicalDeviceVulkan11Features have11 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES,
                                              .pNext = &have12};
   VkPhysicalDeviceFeatures2 have = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &have11};
   vkGetPhysicalDeviceFeatures2(phys, &have);
   if (!have.features.geometryShader || !have.features.tessellationShader) {
      fprintf(stderr, "geometryShader %u, tessellationShader %u\n", have.features.geometryShader,
              have.features.tessellationShader);
      return 1;
   }
   /* Without the first one what the geometry shaders store may be missing, without the last one -count. */
   printf("vertexPipelineStoresAndAtomics %u, multiDrawIndirect %u, drawIndirectFirstInstance %u, point size %u, "
          "shaderDrawParameters %u, drawIndirectCount %u\n", have.features.vertexPipelineStoresAndAtomics,
          have.features.multiDrawIndirect, have.features.drawIndirectFirstInstance,
          have.features.shaderTessellationAndGeometryPointSize, have11.shaderDrawParameters, have12.drawIndirectCount);
   VkPhysicalDeviceVulkan12Features f12 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
                                           .drawIndirectCount = have12.drawIndirectCount};
   VkPhysicalDeviceVulkan11Features f11 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES, .pNext = &f12,
                                           .shaderDrawParameters = have11.shaderDrawParameters};
   const VkPhysicalDeviceFeatures2 f = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &f11,
      .features = {.geometryShader = true, .tessellationShader = true,
                   .multiDrawIndirect = have.features.multiDrawIndirect,
                   .drawIndirectFirstInstance = have.features.drawIndirectFirstInstance,
                   .vertexPipelineStoresAndAtomics = have.features.vertexPipelineStoresAndAtomics,
                   .shaderTessellationAndGeometryPointSize = have.features.shaderTessellationAndGeometryPointSize}};
   const float prio = 1;
   const VkDeviceQueueCreateInfo qi = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1,
                                       .pQueuePriorities = &prio};
   const VkDeviceCreateInfo di = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &f, .queueCreateInfoCount = 1,
                                  .pQueueCreateInfos = &qi};
   CHECK(vkCreateDevice(phys, &di, NULL, &dev));
#define F(f) f = (PFN_##f)vkGetDeviceProcAddr(dev, #f); if (!f) { fprintf(stderr, "%s missing\n", #f); return 1; }
   FUNCS(F)
#undef F
   VkQueue queue;
   vkGetDeviceQueue(dev, 0, 0, &queue);

   uint8_t *input;
   uint32_t *stored;
   uint8_t *pixels;
   VkBuffer in = buffer(16384, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                                  VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, (void **)&input);
   VkBuffer store = buffer(256, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, (void **)&stored);
   VkBuffer read = buffer(PIXELS, VK_BUFFER_USAGE_TRANSFER_DST_BIT, (void **)&pixels);
   for (uint32_t i = 0; i < 256; i++)
      memcpy(input + i * 16, (float[]){0.2f + 0.05f * (i % 7), 0.1f + 0.06f * (i % 5), 0, 1}, 16);
   for (uint32_t i = 0; i < 16; i++)
      memcpy(input + INSTANCE + i * 16, (float[]){1.0f - 0.15f * (i % 4), 0.4f + 0.2f * (i % 4), 1, 1}, 16);

   VkImage image;
   VkImageView view;
   VkFramebuffer fb;
   VkMemoryRequirements req;
   VkDeviceMemory mem;
   const VkImageCreateInfo ii = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D,
      .format = VK_FORMAT_R8G8B8A8_UNORM, .extent = {W, W, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1,
      .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
   CHECK(vkCreateImage(dev, &ii, NULL, &image));
   vkGetImageMemoryRequirements(dev, image, &req);
   const VkMemoryAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size,
                                    .memoryTypeIndex = memory_type(req.memoryTypeBits, 0)};
   CHECK(vkAllocateMemory(dev, &ai, NULL, &mem));
   CHECK(vkBindImageMemory(dev, image, mem, 0));
   const VkImageViewCreateInfo ivi = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = image,
      .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = ii.format, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
   CHECK(vkCreateImageView(dev, &ivi, NULL, &view));
   const VkAttachmentDescription att = {.format = ii.format, .samples = 1, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
      .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
      .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE, .finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL};
   const VkAttachmentReference ref = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
   const VkSubpassDescription sub = {.colorAttachmentCount = 1, .pColorAttachments = &ref};
   const VkSubpassDependency dep = {0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
      VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, 0};
   const VkRenderPassCreateInfo rpi = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, .attachmentCount = 1,
      .pAttachments = &att, .subpassCount = 1, .pSubpasses = &sub, .dependencyCount = 1, .pDependencies = &dep};
   CHECK(vkCreateRenderPass(dev, &rpi, NULL, &rp));
   const VkFramebufferCreateInfo fi = {.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = rp,
      .attachmentCount = 1, .pAttachments = &view, .width = W, .height = W, .layers = 1};
   CHECK(vkCreateFramebuffer(dev, &fi, NULL, &fb));

   const VkShaderStageFlags pre = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT |
                                  VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT | VK_SHADER_STAGE_GEOMETRY_BIT;
   const VkDescriptorSetLayoutBinding bind = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_GEOMETRY_BIT, NULL};
   const VkDescriptorSetLayoutCreateInfo li = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
                                               .bindingCount = 1, .pBindings = &bind};
   VkDescriptorSetLayout dsl;
   CHECK(vkCreateDescriptorSetLayout(dev, &li, NULL, &dsl));
   const VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1};
   const VkDescriptorPoolCreateInfo poi = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 1,
                                           .poolSizeCount = 1, .pPoolSizes = &ps};
   VkDescriptorPool pool;
   CHECK(vkCreateDescriptorPool(dev, &poi, NULL, &pool));
   const VkDescriptorSetAllocateInfo si = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
                                           .descriptorPool = pool, .descriptorSetCount = 1, .pSetLayouts = &dsl};
   VkDescriptorSet set;
   CHECK(vkAllocateDescriptorSets(dev, &si, &set));
   const VkDescriptorBufferInfo dbi = {store, 0, 256};
   const VkWriteDescriptorSet wr = {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .descriptorCount = 1,
      .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &dbi};
   vkUpdateDescriptorSets(dev, 1, &wr, 0, NULL);
   const VkPushConstantRange range = {pre, 0, 12};
   const VkPipelineLayoutCreateInfo pli = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1,
      .pSetLayouts = &dsl, .pushConstantRangeCount = 1, .pPushConstantRanges = &range};
   CHECK(vkCreatePipelineLayout(dev, &pli, NULL, &layout));

   const VkCommandPoolCreateInfo cpi = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                                        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};
   VkCommandPool cp;
   VkCommandBuffer c;
   VkFence fence;
   CHECK(vkCreateCommandPool(dev, &cpi, NULL, &cp));
   const VkCommandBufferAllocateInfo cai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp,
                                            .commandBufferCount = 1};
   CHECK(vkAllocateCommandBuffers(dev, &cai, &c));
   const VkFenceCreateInfo fci = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
   CHECK(vkCreateFence(dev, &fci, NULL, &fence));
   FILE *out = fopen(argv[2], "wb");
   if (!out) { perror(argv[2]); return 2; }

   for (uint32_t i = 0; i < PIPES; i++) {
      const struct pipe *p = &pipes[i];
      const uint32_t k = p->mode ? 1 : p->k;
      VkPipeline pipeline = VK_NULL_HANDLE;
      uint16_t *index = (uint16_t *)(input + INDEX);
      for (uint32_t j = 0; j < 128; j++)
         index[j] = p->mode && j % 7 == 6 ? 0xffff : j;
      const VkDrawIndirectCommand cmds[] = {{8 * k, 1, 0, 0}, {5 * k, 2, 7 * k, 1}, {4 * k, 1, 12 * k, 3}};
      for (uint32_t j = 0; j < 3; j++)
         memcpy(input + DRAWS + j * 32, &cmds[j], sizeof(cmds[j]));
      *(uint32_t *)(input + COUNT) = 2;
      for (uint32_t kind = 0; kind < KINDS; kind++) {
         struct head h = {0};
         snprintf(h.name, sizeof(h.name), "%s-%s", p->name, kinds[kind]);
         if (argc > 3 && strcmp(argv[3], h.name))
            continue;
         fprintf(stderr, "%s\n", h.name); /* the last one named is the one that hung */
         if (!pipeline)
            pipeline = make(p);
         memset(stored, 0, 256);
         memset(pixels, 0, PIXELS);
         const VkCommandBufferBeginInfo bi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
         CHECK(vkBeginCommandBuffer(c, &bi));
         const VkClearValue clear = {0};
         const VkRenderPassBeginInfo ri = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = rp,
            .framebuffer = fb, .renderArea = {{0, 0}, {W, W}}, .clearValueCount = 1, .pClearValues = &clear};
         vkCmdBeginRenderPass(c, &ri, VK_SUBPASS_CONTENTS_INLINE);
         vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
         vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, NULL);
         vkCmdBindVertexBuffers(c, 0, 2, (VkBuffer[]){in, in}, (VkDeviceSize[]){0, INSTANCE});
         const struct { int32_t k, mode; float size; } push = {p->k, p->mode, 0.3f};
         vkCmdPushConstants(c, layout, pre, 0, 12, &push);
         draw(c, p, kind, in);
         vkCmdEndRenderPass(c);
         const VkBufferImageCopy copy = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {W, W, 1}};
         vkCmdCopyImageToBuffer(c, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, read, 1, &copy);
         const VkMemoryBarrier mb = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
            .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
         vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_GEOMETRY_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                              VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
         CHECK(vkEndCommandBuffer(c));
         const VkSubmitInfo sub_info = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &c};
         CHECK(vkQueueSubmit(queue, 1, &sub_info, fence));
         CHECK(vkWaitForFences(dev, 1, &fence, true, 5000000000ull));
         CHECK(vkResetFences(dev, 1, &fence));
         h.n = stored[0];
         h.sum = stored[1];
         fwrite(&h, sizeof(h), 1, out);
         fwrite(pixels, PIXELS, 1, out);
      }
   }
   fclose(out);
   printf("all drawn\n");
   return 0;
}
