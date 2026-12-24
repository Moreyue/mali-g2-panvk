/* Does transform feedback (PANVK_G2_XFB) capture what the vendor's driver captures?
 *
 * usage: vulkan_xfb <driver.so> <out file> [case]     captures every pipeline with every kind of draw, or
 *                                                    those whose name begins like that
 *        vulkan_xfb cmp <a> <b>                       compares buffers, counters and queries
 * A case is <pipeline>-<draw>: direct, instanced, indexed (an offset, a restart for strips), indirect, multi (three),
 * count (two of three by the count buffer), many (five draws of one capture), full (buffer 0 runs out in the middle
 * of a primitive), pause (stopped and resumed by the counter buffers, with other work in between), bytes
 * (vkCmdDrawIndirectByteCount of what was captured before) and twice (one command buffer submitted two times).
 * "ok" is the same bytes in the same order. Where that fails, "set" is the same primitives, each of them perhaps
 * starting at another vertex: the order of the tessellator's is up to the driver. Shaders: fixtures/xfb/xfb.glsl.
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
#include "xfb_spv.h"

#define CHECK(call) do { VkResult r_ = (call); if (r_ != VK_SUCCESS) { \
   fprintf(stderr, "%s failed: %d\n", #call, r_); exit(1); } } while (0)
#define FUNCS(F) F(vkGetDeviceQueue) F(vkCreateBuffer) F(vkGetBufferMemoryRequirements) F(vkAllocateMemory) \
   F(vkBindBufferMemory) F(vkMapMemory) F(vkCreateImage) F(vkGetImageMemoryRequirements) F(vkBindImageMemory) \
   F(vkCreateImageView) F(vkCreateRenderPass) F(vkCreateFramebuffer) F(vkCreateShaderModule) \
   F(vkCreatePipelineLayout) F(vkCreateGraphicsPipelines) F(vkCreateCommandPool) F(vkAllocateCommandBuffers) \
   F(vkBeginCommandBuffer) F(vkEndCommandBuffer) F(vkCmdPipelineBarrier) F(vkCmdBeginRenderPass) \
   F(vkCmdEndRenderPass) F(vkCmdBindPipeline) F(vkCmdBindVertexBuffers) F(vkCmdBindIndexBuffer) F(vkCmdDraw) \
   F(vkCmdDrawIndexed) F(vkCmdDrawIndirect) F(vkCmdDrawIndirectCount) F(vkCreateFence) F(vkResetFences) \
   F(vkWaitForFences) F(vkQueueSubmit) F(vkCreateQueryPool) F(vkCmdResetQueryPool) F(vkCmdBeginQueryIndexedEXT) \
   F(vkCmdEndQueryIndexedEXT) F(vkCmdCopyQueryPoolResults) F(vkGetQueryPoolResults) \
   F(vkCmdBindTransformFeedbackBuffersEXT) F(vkCmdBeginTransformFeedbackEXT) F(vkCmdEndTransformFeedbackEXT) \
   F(vkCmdDrawIndirectByteCountEXT)
#define F(n) static PFN_##n n;
FUNCS(F)
#undef F

#define W 64
#define INSTANCE 4096 /* in the input buffer; the vertices are at 0 */
#define INDEX 8192
#define DRAWS 12288
#define COUNT 12800
#define ROOM 65536 /* of each of the four buffers */
struct result {
   char name[48];
   uint32_t prim, stride[4];   /* vertices per primitive */
   uint32_t counter[4];
   uint64_t got[4][3];         /* vkGetQueryPoolResults: written, needed, available */
   uint64_t copied64[4][3];
   uint32_t copied32[4][2];
   uint8_t data[4][ROOM];
};

static VkDevice dev;
static VkPhysicalDeviceMemoryProperties mp;
static VkPipelineLayout layout;
static VkRenderPass rp;
static bool count_draw;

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
   struct code vs, tcs, tes, gs;
   VkPrimitiveTopology topology;
   uint32_t k, prim; /* vertices of a primitive that is drawn (0: strips), and of one that is captured */
   bool streams;
} pipes[] = {
#define T(t) VK_PRIMITIVE_TOPOLOGY_##t
   {"vs-points", C(vsx0), NONE, NONE, NONE, T(POINT_LIST), 1, 1, false},
   {"vs-lines", C(vsx0), NONE, NONE, NONE, T(LINE_LIST), 2, 2, false},
   {"vs-line-strip", C(vsx0), NONE, NONE, NONE, T(LINE_STRIP), 0, 2, false},
   {"vs-tris", C(vsx0), NONE, NONE, NONE, T(TRIANGLE_LIST), 3, 3, false},
   {"vs-tri-strip", C(vsx0), NONE, NONE, NONE, T(TRIANGLE_STRIP), 0, 3, false},
   {"vs-tri-fan", C(vsx0), NONE, NONE, NONE, T(TRIANGLE_FAN), 0, 3, false},
   {"vs-lines-adj", C(vsx0), NONE, NONE, NONE, T(LINE_LIST_WITH_ADJACENCY), 4, 2, false},
   {"vs-line-strip-adj", C(vsx0), NONE, NONE, NONE, T(LINE_STRIP_WITH_ADJACENCY), 0, 2, false},
   {"vs-tris-adj", C(vsx0), NONE, NONE, NONE, T(TRIANGLE_LIST_WITH_ADJACENCY), 6, 3, false},
   {"vs-tri-strip-adj", C(vsx0), NONE, NONE, NONE, T(TRIANGLE_STRIP_WITH_ADJACENCY), 0, 3, false},
   {"tes-quads", C(vs), C(tcs), C(tes0), NONE, T(PATCH_LIST), 4, 3, false},
   {"tes-quads-cw", C(vs), C(tcs), C(tes1), NONE, T(PATCH_LIST), 4, 3, false},
   {"tes-lines", C(vs), C(tcs), C(tes2), NONE, T(PATCH_LIST), 4, 2, false},
   {"tes-points", C(vs), C(tcs), C(tes3), NONE, T(PATCH_LIST), 4, 1, false},
   {"gs-static", C(vs), NONE, NONE, C(gs_static), T(POINT_LIST), 1, 3, false},
   {"gs-dynamic", C(vs), NONE, NONE, C(gs_dynamic), T(TRIANGLE_LIST), 3, 3, false},
   {"gs-dynamic-strip", C(vs), NONE, NONE, C(gs_dynamic), T(TRIANGLE_STRIP), 0, 3, false},
   {"gs-lines", C(vs), NONE, NONE, C(gs_lines), T(LINE_LIST_WITH_ADJACENCY), 4, 2, false},
   {"gs-streams", C(vs), NONE, NONE, C(gs_streams), T(POINT_LIST), 1, 1, true},
   {"tes-gs-dynamic", C(vs), C(tcs), C(tesg), C(gs_dynamic), T(PATCH_LIST), 4, 3, false},
   /* The vendor has no clip distances: compared with vs-tris in the same run, whose shader writes the same numbers
    * to a variable. */
   {"clip-tris", C(vsx1), NONE, NONE, NONE, T(TRIANGLE_LIST), 3, 3, false},
};
#define PIPES (sizeof(pipes) / sizeof(pipes[0]))
enum { DIRECT, INSTANCED, INDEXED, INDIRECT, MULTI, COUNTED, MANY, FULL, PAUSE, BYTES, TWICE };
static const char *const kinds[] = {"direct", "instanced", "indexed", "indirect", "multi", "count", "many", "full",
                                    "pause", "bytes", "twice"};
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
   const struct code fs = C(fs);
   const struct { VkShaderStageFlagBits bit; const struct code *c; } in[] = {
      {VK_SHADER_STAGE_VERTEX_BIT, &p->vs}, {VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT, &p->tcs},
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
   const VkVertexInputAttributeDescription va[] = {{0, 0, VK_FORMAT_R32G32B32A32_UINT, 0},
                                                   {1, 1, VK_FORMAT_R32G32B32A32_UINT, 0}};
   const VkPipelineVertexInputStateCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
      .vertexBindingDescriptionCount = 2, .pVertexBindingDescriptions = vb,
      .vertexAttributeDescriptionCount = 2, .pVertexAttributeDescriptions = va};
   const VkPipelineInputAssemblyStateCreateInfo ia = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = p->topology,
      .primitiveRestartEnable = !p->k};
   const VkPipelineTessellationStateCreateInfo ts = {.sType = VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_STATE_CREATE_INFO,
      .patchControlPoints = 4};
   const VkViewport view = {0, 0, W, W, 0, 1};
   const VkRect2D scissor = {{0, 0}, {W, W}};
   const VkPipelineViewportStateCreateInfo vp = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
      .viewportCount = 1, .pViewports = &view, .scissorCount = 1, .pScissors = &scissor};
   const VkPipelineRasterizationStateCreateInfo rs = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,  .lineWidth = 1};
   const VkPipelineMultisampleStateCreateInfo ms = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
      .rasterizationSamples = 1};
   const VkPipelineColorBlendAttachmentState att = {.colorWriteMask = 0xf};
   const VkPipelineColorBlendStateCreateInfo cb = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
      .attachmentCount = 1, .pAttachments = &att};
   const VkGraphicsPipelineCreateInfo gi = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .stageCount = n,
      .pStages = stages, .pVertexInputState = &vi, .pInputAssemblyState = &ia,
      .pTessellationState = p->tcs.words ? &ts : NULL, .pViewportState = &vp, .pRasterizationState = &rs,
      .pMultisampleState = &ms, .pColorBlendState = &cb, .layout = layout, .renderPass = rp};
   VkPipeline pipeline;
   CHECK(vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &gi, NULL, &pipeline));
   return pipeline;
}

static void
draw(VkCommandBuffer c, const struct pipe *p, uint32_t kind, VkBuffer in)
{
   const uint32_t k = p->k ? p->k : 1;
   switch (kind) {
   case INSTANCED: vkCmdDraw(c, 12 * k + k - 1, 3, 2 * k, 1); break; /* the last one is not whole */
   case INDEXED:
      vkCmdBindIndexBuffer(c, in, INDEX, VK_INDEX_TYPE_UINT16);
      vkCmdDrawIndexed(c, p->k ? 12 * k : 40, 2, 2 * k, 3, 0);
      break;
   case INDIRECT: vkCmdDrawIndirect(c, in, DRAWS, 1, 32); break;
   case MULTI: vkCmdDrawIndirect(c, in, DRAWS, 3, 32); break;
   case COUNTED: /* the vendor has no drawIndirectCount: the same two draws */
      if (count_draw)
         vkCmdDrawIndirectCount(c, in, DRAWS, in, COUNT, 3, 32);
      else
         vkCmdDrawIndirect(c, in, DRAWS, 2, 32);
      break;
   case MANY:
      for (uint32_t i = 0; i < 5; i++)
         vkCmdDraw(c, (i + 1) * 2 * k, 1 + (i & 1), i * k, i);
      break;
   default: vkCmdDraw(c, 16 * k, 1, 0, 0); break;
   }
}

static uint32_t prim_words;
static int by_words(const void *a, const void *b) { return memcmp(a, b, prim_words * 4); }

/* The primitives of a buffer, each beginning with its smallest vertex, sorted */
static uint32_t *
sorted(const uint8_t *data, uint32_t stride, uint32_t prim, uint32_t prims)
{
   uint32_t *out = calloc(prims + 1, (size_t)stride * prim);
   for (uint32_t i = 0; i < prims; i++) {
      const uint8_t *from = data + (size_t)i * stride * prim;
      uint8_t *to = (uint8_t *)out + (size_t)i * stride * prim;
      uint32_t least = 0;
      for (uint32_t v = 1; v < prim; v++)
         if (memcmp(from + v * stride, from + least * stride, stride) < 0)
            least = v;
      for (uint32_t v = 0; v < prim; v++)
         memcpy(to + v * stride, from + (prim == 3 ? (least + v) % 3 : v) * stride, stride);
   }
   prim_words = stride * prim / 4;
   qsort(out, prims, (size_t)stride * prim, by_words);
   return out;
}

static int
compare(const char *pa, const char *pb)
{
   FILE *fa = fopen(pa, "rb"), *fb = fopen(pb, "rb");
   struct result *a = malloc(sizeof(*a)), *b = malloc(sizeof(*b));
   uint32_t cases = 0, bad = 0, sets = 0;
   if (!fa || !fb)
      return 2;
   while (fread(a, sizeof(*a), 1, fa) == 1 && fread(b, sizeof(*b), 1, fb) == 1) {
      if (strcmp(a->name, b->name))
         return 2;
      char why[256] = "";
      size_t at = 0;
      bool set = false;
#define WHY(...) at += snprintf(why + at, at < sizeof(why) ? sizeof(why) - at : 0, __VA_ARGS__)
      if (memcmp(a->counter, b->counter, sizeof(a->counter)))
         WHY(" counters");
      if (memcmp(a->got, b->got, sizeof(a->got)))
         WHY(" queries");
      /* The vendor's driver copies 0 for the draws with a count buffer: what the host gets is right. */
      if (memcmp(b->got, b->copied64, sizeof(b->copied64)))
         WHY(" copied64");
      for (uint32_t i = 0; i < 4; i++)
         if (b->copied32[i][0] != (uint32_t)b->got[i][0] || b->copied32[i][1] != (uint32_t)b->got[i][1])
            WHY(" copied32");
      for (uint32_t i = 0; i < 4; i++) {
         uint32_t first = 0;
         while (first < ROOM && a->data[i][first] == b->data[i][first])
            first++;
         if (first == ROOM)
            continue;
         const uint32_t size = a->stride[i] * a->prim, prims = size ? a->counter[i] / size : 0;
         if (a->counter[i] == b->counter[i] && prims && prims * size <= ROOM &&
             !memcmp(a->data[i] + prims * size, b->data[i] + prims * size, ROOM - prims * size)) {
            uint32_t *x = sorted(a->data[i], a->stride[i], a->prim, prims);
            uint32_t *y = sorted(b->data[i], b->stride[i], b->prim, prims);
            const bool same = !memcmp(x, y, prims * size);
            free(x);
            free(y);
            if (same) {
               set = true;
               continue;
            }
         }
         WHY(" buffer%u at %u (vertex %u)", i, first, a->stride[i] ? first / a->stride[i] : 0);
      }
      printf("%s %-26s bytes %5u/%5u %5u/%5u %5u/%5u %5u/%5u prims %3u of %3u / %3u of %3u%s\n",
             at ? "BAD" : set ? "set" : "ok ", a->name, a->counter[0], b->counter[0], a->counter[1], b->counter[1],
             a->counter[2], b->counter[2], a->counter[3], b->counter[3], (uint32_t)a->got[0][0], (uint32_t)a->got[0][1],
             (uint32_t)b->got[0][0], (uint32_t)b->got[0][1], why);
      cases++;
      bad += at != 0;
      sets += !at && set;
   }
   printf("XFB_RESULT bad=%u/%u other_order=%u\n", bad, cases, sets);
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
   const VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "g2_xfb",
                                  .apiVersion = VK_API_VERSION_1_2};
   const VkInstanceCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
   VkInstance instance;
   CHECK(create(&ici, NULL, &instance));
#define I(n) PFN_##n n = (PFN_##n)get(instance, #n)
   I(vkEnumeratePhysicalDevices); I(vkGetPhysicalDeviceMemoryProperties); I(vkGetPhysicalDeviceFeatures2);
   I(vkGetPhysicalDeviceProperties2); I(vkCreateDevice); I(vkGetDeviceProcAddr);
   uint32_t n = 1;
   VkPhysicalDevice phys;
   const VkResult en = vkEnumeratePhysicalDevices(instance, &n, &phys);
   if (en != VK_SUCCESS && en != VK_INCOMPLETE) return 1;
   vkGetPhysicalDeviceMemoryProperties(phys, &mp);
   VkPhysicalDeviceVulkan12Features have12 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
   VkPhysicalDeviceTransformFeedbackFeaturesEXT havex = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TRANSFORM_FEEDBACK_FEATURES_EXT, .pNext = &have12};
   VkPhysicalDeviceFeatures2 have = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &havex};
   vkGetPhysicalDeviceFeatures2(phys, &have);
   havex.pNext = NULL;
   VkPhysicalDeviceTransformFeedbackPropertiesEXT px = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TRANSFORM_FEEDBACK_PROPERTIES_EXT};
   VkPhysicalDeviceProperties2 props = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, .pNext = &px};
   vkGetPhysicalDeviceProperties2(phys, &props);
   printf("%s: transformFeedback %u, geometryStreams %u, streams %u, buffers %u, stride %u, queries %u, "
          "draw %u, stream select %u, drawIndirectCount %u\n", props.properties.deviceName, havex.transformFeedback, havex.geometryStreams,
          px.maxTransformFeedbackStreams, px.maxTransformFeedbackBuffers, px.maxTransformFeedbackBufferDataStride,
          px.transformFeedbackQueries, px.transformFeedbackDraw, px.transformFeedbackRasterizationStreamSelect,
          have12.drawIndirectCount);
   if (!havex.transformFeedback || !havex.geometryStreams || !px.transformFeedbackQueries)
      return 1;
   VkPhysicalDeviceVulkan12Features f12 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
                                           .pNext = &havex, .drawIndirectCount = have12.drawIndirectCount};
   VkPhysicalDeviceVulkan11Features f11 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES, .pNext = &f12,
                                           .shaderDrawParameters = true};
   const VkPhysicalDeviceFeatures2 f = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &f11,
      .features = {.geometryShader = true, .tessellationShader = true, .multiDrawIndirect = true,
                   .drawIndirectFirstInstance = true, .shaderClipDistance = have.features.shaderClipDistance,
                   .shaderTessellationAndGeometryPointSize = have.features.shaderTessellationAndGeometryPointSize}};
   const float prio = 1;
   const VkDeviceQueueCreateInfo qi = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1,
                                       .pQueuePriorities = &prio};
   const char *const ext = VK_EXT_TRANSFORM_FEEDBACK_EXTENSION_NAME;
   const VkDeviceCreateInfo di = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &f, .queueCreateInfoCount = 1,
                                  .pQueueCreateInfos = &qi, .enabledExtensionCount = 1,
                                  .ppEnabledExtensionNames = &ext};
   CHECK(vkCreateDevice(phys, &di, NULL, &dev));
#define F(f) f = (PFN_##f)vkGetDeviceProcAddr(dev, #f); if (!f) { fprintf(stderr, "%s missing\n", #f); return 1; }
   FUNCS(F)
#undef F
   VkQueue queue;
   vkGetDeviceQueue(dev, 0, 0, &queue);

   count_draw = have12.drawIndirectCount;
   uint8_t *input, *data;
   uint32_t *counters;
   uint64_t *copied;
   VkBuffer in = buffer(16384, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                                  VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, (void **)&input);
   VkBuffer cap = buffer(4 * ROOM, VK_BUFFER_USAGE_TRANSFORM_FEEDBACK_BUFFER_BIT_EXT |
                                      VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, (void **)&data);
   VkBuffer cnt = buffer(256, VK_BUFFER_USAGE_TRANSFORM_FEEDBACK_COUNTER_BUFFER_BIT_EXT |
                                 VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, (void **)&counters);
   VkBuffer res = buffer(1024, VK_BUFFER_USAGE_TRANSFER_DST_BIT, (void **)&copied);
   for (uint32_t i = 0; i < 256; i++)
      memcpy(input + i * 16, (uint32_t[]){i ^ 0x55, i + 1000, 0, 0}, 16);
   for (uint32_t i = 0; i < 16; i++)
      memcpy(input + INSTANCE + i * 16, (uint32_t[]){i + 7, i + 2000, 0, 0}, 16);

   VkImage image;
   VkImageView view;
   VkFramebuffer fb;
   VkMemoryRequirements req;
   VkDeviceMemory mem;
   const VkImageCreateInfo ii = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D,
      .format = VK_FORMAT_R8G8B8A8_UNORM, .extent = {W, W, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1,
      .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT};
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
      .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE, .finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
   const VkAttachmentReference ref = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
   const VkSubpassDescription sub = {.colorAttachmentCount = 1, .pColorAttachments = &ref};
   const VkRenderPassCreateInfo rpi = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, .attachmentCount = 1,
      .pAttachments = &att, .subpassCount = 1, .pSubpasses = &sub};
   CHECK(vkCreateRenderPass(dev, &rpi, NULL, &rp));
   const VkFramebufferCreateInfo fi = {.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = rp,
      .attachmentCount = 1, .pAttachments = &view, .width = W, .height = W, .layers = 1};
   CHECK(vkCreateFramebuffer(dev, &fi, NULL, &fb));
   const VkPipelineLayoutCreateInfo pli = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
   CHECK(vkCreatePipelineLayout(dev, &pli, NULL, &layout));

   VkQueryPool pool;
   const VkQueryPoolCreateInfo qpi = {.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
      .queryType = VK_QUERY_TYPE_TRANSFORM_FEEDBACK_STREAM_EXT, .queryCount = 4};
   CHECK(vkCreateQueryPool(dev, &qpi, NULL, &pool));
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
   struct result *r = calloc(1, sizeof(*r)), *tris = calloc(KINDS, sizeof(*tris));
   uint32_t clip_bad = 0;

   for (uint32_t i = 0; i < PIPES; i++) {
      const struct pipe *p = &pipes[i];
      const bool clip = p->vs.words == vsx1_spv;
      if (clip && !have.features.shaderClipDistance)
         continue;
      const uint32_t k = p->k ? p->k : 1;
      VkPipeline pipeline = VK_NULL_HANDLE;
      uint16_t *index = (uint16_t *)(input + INDEX);
      for (uint32_t j = 0; j < 128; j++)
         index[j] = !p->k && j % 11 == 10 ? 0xffff : j * 7 % 64;
      const VkDrawIndirectCommand cmds[] = {{8 * k, 1, k, 0}, {5 * k, 2, 7 * k, 1}, {4 * k, 1, 12 * k, 3}};
      for (uint32_t j = 0; j < 3; j++)
         memcpy(input + DRAWS + j * 32, &cmds[j], sizeof(cmds[j]));
      *(uint32_t *)(input + COUNT) = 2;
      for (uint32_t kind = 0; kind < KINDS; kind++) {
         memset(r, 0, sizeof(*r));
         snprintf(r->name, sizeof(r->name), "%s-%s", p->name, kinds[kind]);
         if (argc > 3 && strncmp(argv[3], r->name, strlen(argv[3])))
            continue;
         fprintf(stderr, "%s\n", r->name); /* the last one named is the one that hung */
         if (!pipeline)
            pipeline = make(p);
         r->prim = p->prim;
         const bool vsx = p->vs.words == vsx0_spv || p->vs.words == vsx1_spv;
         const uint32_t strides[4] = {32, 20, 28, 8};
         const uint32_t buffers = p->streams ? 4 : vsx ? 3 : 2, streams = p->streams ? 4 : 1;
         memcpy(r->stride, strides, sizeof(strides[0]) * buffers);
         memset(data, 0xcd, 4 * ROOM);
         memset(counters, 0, 256);
         memset(copied, 0, 1024);

         const VkBuffer caps[4] = {cap, cap, cap, cap}, cnts[4] = {cnt, cnt, cnt, cnt};
         const VkDeviceSize caps_at[4] = {0, ROOM, 2 * ROOM, 3 * ROOM}, cnts_at[4] = {0, 4, 8, 12};
         VkDeviceSize caps_size[4] = {ROOM, ROOM, ROOM, ROOM};
         if (kind == FULL)
            caps_size[0] = 32 * 7 + 24;
         const VkCommandBufferBeginInfo bi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
         const VkClearValue clear = {0};
         const VkRenderPassBeginInfo ri = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = rp,
            .framebuffer = fb, .renderArea = {{0, 0}, {W, W}}, .clearValueCount = 1, .pClearValues = &clear};
         const VkMemoryBarrier again = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
            .srcAccessMask = VK_ACCESS_TRANSFORM_FEEDBACK_COUNTER_WRITE_BIT_EXT | VK_ACCESS_TRANSFORM_FEEDBACK_WRITE_BIT_EXT,
            .dstAccessMask = VK_ACCESS_TRANSFORM_FEEDBACK_COUNTER_READ_BIT_EXT | VK_ACCESS_INDIRECT_COMMAND_READ_BIT |
                             VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_TRANSFORM_FEEDBACK_WRITE_BIT_EXT};
#define BETWEEN() vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_TRANSFORM_FEEDBACK_BIT_EXT, \
   VK_PIPELINE_STAGE_TRANSFORM_FEEDBACK_BIT_EXT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | \
   VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0, 1, &again, 0, NULL, 0, NULL)
         CHECK(vkBeginCommandBuffer(c, &bi));
         vkCmdResetQueryPool(c, pool, 0, 4);
         vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
         vkCmdBindVertexBuffers(c, 0, 2, (VkBuffer[]){in, in}, (VkDeviceSize[]){0, INSTANCE});
         vkCmdBindTransformFeedbackBuffersEXT(c, 0, buffers, caps, caps_at, caps_size);
         if (kind == BYTES) {
            /* The first pass writes 16 k vertices, or what becomes of them, and the second draws as many vertices as
             * there are times 64 bytes in all but the first 64. (The vendor rounds up what the specification rounds
             * down: gs-streams.) */
            vkCmdBeginRenderPass(c, &ri, VK_SUBPASS_CONTENTS_INLINE);
            vkCmdBeginTransformFeedbackEXT(c, 0, 0, NULL, NULL);
            draw(c, p, DIRECT, in);
            vkCmdEndTransformFeedbackEXT(c, 0, buffers, cnts, cnts_at);
            vkCmdEndRenderPass(c);
            BETWEEN();
         }
         for (uint32_t s = 0; s < streams; s++)
            vkCmdBeginQueryIndexedEXT(c, pool, s, 0, s);
         vkCmdBeginRenderPass(c, &ri, VK_SUBPASS_CONTENTS_INLINE);
         vkCmdBeginTransformFeedbackEXT(c, 0, 0, NULL, NULL);
         if (kind == BYTES)
            vkCmdDrawIndirectByteCountEXT(c, 2, 1, cnt, 0, 64, 64);
         else
            draw(c, p, kind, in);
         if (kind == PAUSE) {
            vkCmdEndTransformFeedbackEXT(c, 0, buffers, cnts, cnts_at);
            draw(c, p, INSTANCED, in);
            vkCmdEndRenderPass(c);
            BETWEEN();
            vkCmdBeginRenderPass(c, &ri, VK_SUBPASS_CONTENTS_INLINE);
            vkCmdBeginTransformFeedbackEXT(c, 0, buffers, cnts, cnts_at);
            draw(c, p, INDIRECT, in);
         }
         /* The counters of the first pass of BYTES are still being read. */
         const VkDeviceSize last_at[4] = {32, 36, 40, 44};
         vkCmdEndTransformFeedbackEXT(c, 0, buffers, cnts, last_at);
         vkCmdEndRenderPass(c);
         for (uint32_t s = 0; s < streams; s++)
            vkCmdEndQueryIndexedEXT(c, pool, s, s);
         vkCmdCopyQueryPoolResults(c, pool, 0, streams, res, 0, 24,
                                   VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
         vkCmdCopyQueryPoolResults(c, pool, 0, streams, res, 512, 8, VK_QUERY_RESULT_WAIT_BIT);
         const VkMemoryBarrier host = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
            .srcAccessMask = VK_ACCESS_TRANSFORM_FEEDBACK_COUNTER_WRITE_BIT_EXT |
                             VK_ACCESS_TRANSFORM_FEEDBACK_WRITE_BIT_EXT | VK_ACCESS_TRANSFER_WRITE_BIT,
            .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
         vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_TRANSFORM_FEEDBACK_BIT_EXT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                              VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &host, 0, NULL, 0, NULL);
         CHECK(vkEndCommandBuffer(c));
         for (uint32_t t = 0; t < (kind == TWICE ? 2u : 1u); t++) {
            const VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &c};
            if (t)
               memset(data, 0xcd, 4 * ROOM);
            CHECK(vkQueueSubmit(queue, 1, &si, fence));
            CHECK(vkWaitForFences(dev, 1, &fence, true, 5000000000ull));
            CHECK(vkResetFences(dev, 1, &fence));
         }
         CHECK(vkGetQueryPoolResults(dev, pool, 0, streams, sizeof(r->got), r->got, 24,
                                     VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT));
         memcpy(r->copied64, copied, sizeof(r->copied64));
         memcpy(r->copied32, (uint8_t *)copied + 512, sizeof(r->copied32));
         memcpy(r->counter, counters + 8, sizeof(r->counter));
         memcpy(r->data, data, sizeof(r->data));
         if (!strcmp(p->name, "vs-tris"))
            tris[kind] = *r;
         if (clip && argc < 4 && memcmp(&r->prim, &tris[kind].prim, sizeof(*r) - offsetof(struct result, prim))) {
            printf("BAD %s differs from vs-tris\n", r->name);
            clip_bad++;
         }
         fwrite(r, sizeof(*r), 1, out);
      }
   }
   fclose(out);
   printf("all captured, clip distances bad=%u\n", clip_bad);
   return clip_bad != 0;
}
