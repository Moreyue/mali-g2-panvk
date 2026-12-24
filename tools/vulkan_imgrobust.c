/* Image and texel buffer accesses out of bounds, against what robustImageAccess2 and
 * robustBufferAccess2 ask for: reads give 0 with 1 for an alpha the format has not got, writes and
 * atomics change nothing. The view covers part of the levels and layers of its image, so that an
 * access that only leaves the view shows as well.
 *
 * usage: vulkan_imgrobust <driver.so> [verbose 0|1]
 * One IMGR line per case: in = wrong results inside, oob = reads outside that gave something else
 * than asked for (raw = those that gave texels of the image), spill = texels changed that no write
 * inside went to, miss = writes inside that did not land.
 * Build: tools/imgrobust-build.sh */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "imgrobust_spv.h"

#define CHECK(call) do { VkResult r_ = (call); if (r_ != VK_SUCCESS) { \
   fprintf(stderr, "%s failed: %d\n", #call, r_); exit(1); } } while (0)
#define FN(X) X(vkGetDeviceQueue) X(vkCreateBuffer) X(vkGetBufferMemoryRequirements) \
   X(vkAllocateMemory) X(vkBindBufferMemory) X(vkMapMemory) X(vkCreateShaderModule) \
   X(vkCreateDescriptorSetLayout) X(vkCreatePipelineLayout) X(vkCreateComputePipelines) \
   X(vkCreateDescriptorPool) X(vkAllocateDescriptorSets) X(vkUpdateDescriptorSets) \
   X(vkCreateCommandPool) X(vkAllocateCommandBuffers) X(vkBeginCommandBuffer) \
   X(vkEndCommandBuffer) X(vkCmdBindPipeline) X(vkCmdBindDescriptorSets) X(vkCmdDispatch) \
   X(vkCmdPipelineBarrier) X(vkCreateFence) X(vkResetFences) X(vkQueueSubmit) \
   X(vkWaitForFences) X(vkCreateImage) X(vkGetImageMemoryRequirements) X(vkBindImageMemory) \
   X(vkCreateImageView) X(vkCreateBufferView) X(vkCmdClearColorImage) \
   X(vkCmdCopyImageToBuffer) X(vkDestroyImage) X(vkDestroyImageView) X(vkFreeMemory) \
   X(vkDestroyPipeline) X(vkDestroyShaderModule) X(vkResetDescriptorPool) \
   X(vkDestroyBufferView) X(vkResetCommandPool) X(vkDestroyPipelineLayout) \
   X(vkDestroyDescriptorSetLayout)
#define DECL(n) static PFN_##n n;
FN(DECL)

static VkPhysicalDeviceMemoryProperties mem_props;
static VkDevice device;

static VkDeviceMemory
mem(VkMemoryRequirements req, VkMemoryPropertyFlags want)
{
   uint32_t type = 0;
   while (type < mem_props.memoryTypeCount &&
          (!(req.memoryTypeBits & (1u << type)) ||
           (mem_props.memoryTypes[type].propertyFlags & want) != want))
      type++;
   VkMemoryAllocateInfo alloc = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
      .allocationSize = req.size, .memoryTypeIndex = type};
   VkDeviceMemory m;
   CHECK(vkAllocateMemory(device, &alloc, NULL, &m));
   return m;
}

static VkBuffer
buffer(VkDeviceSize size, void **map)
{
   VkBufferCreateInfo info = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size,
      .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
               VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT};
   VkBuffer b;
   VkMemoryRequirements req;
   CHECK(vkCreateBuffer(device, &info, NULL, &b));
   vkGetBufferMemoryRequirements(device, b, &req);
   VkDeviceMemory m = mem(req, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                               VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
   CHECK(vkBindBufferMemory(device, b, m, 0));
   CHECK(vkMapMemory(device, m, 0, VK_WHOLE_SIZE, 0, map));
   return b;
}

/* comps: how many components the format has; one: what a texel of ones looks like in memory */
static const struct fmt { const char *name; VkFormat f; int uint, comps, bytes; uint8_t one[16]; }
fmts[] = {
   {"r32ui", VK_FORMAT_R32_UINT, 1, 1, 4, {1}},
   {"rgba32ui", VK_FORMAT_R32G32B32A32_UINT, 1, 4, 16, {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1}},
   {"r8ui", VK_FORMAT_R8_UINT, 1, 1, 1, {1}},
   {"rgba16ui", VK_FORMAT_R16G16B16A16_UINT, 1, 4, 8, {1, 0, 1, 0, 1, 0, 1, 0}},
   {"rgba8", VK_FORMAT_R8G8B8A8_UNORM, 0, 4, 4, {255, 255, 255, 255}},
   {"rg16f", VK_FORMAT_R16G16_SFLOAT, 0, 2, 4, {0, 0x3c, 0, 0x3c}},
   {"rgb10a2", VK_FORMAT_A2B10G10R10_UNORM_PACK32, 0, 4, 4, {255, 255, 255, 255}},
   {"rg11b10f", VK_FORMAT_B10G11R11_UFLOAT_PACK32, 0, 3, 4, {0xc0, 0x03, 0x1e, 0x78}},
   {"r32f", VK_FORMAT_R32_SFLOAT, 0, 1, 4, {0, 0, 0x80, 0x3f}},
};
enum { NF = sizeof(fmts) / sizeof(fmts[0]) };

static const char *const dims[] = {"", "1d", "2d", "3d", "2darray", "buffer", "2dms", "cube"};
static const char *const ops[] = {"load", "store", "atomic", "fetch", "size"};

enum { W0 = 26, H0 = 22, D0 = 12, LAYERS = 9, LEVELS = 4, BASE_LEVEL = 1, BASE_LAYER = 1,
       MAXC = 4096, BUF_OFF = 256, BUF_N = 37, BUF_BYTES = 4096 };

int
main(int argc, char **argv)
{
   setbuf(stdout, NULL);
   if (argc < 2)
      return 2;
   const int verbose = argc > 2 ? atoi(argv[2]) : 0;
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
      .pApplicationName = "g2_imgrobust", .apiVersion = VK_API_VERSION_1_3};
   VkInstanceCreateInfo instance_info = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
      .pApplicationInfo = &application};
   VkInstance instance;
   CHECK(create(&instance_info, NULL, &instance));
#define ILOAD(n) PFN_##n n = (PFN_##n)get(instance, #n);
   ILOAD(vkEnumeratePhysicalDevices)
   ILOAD(vkGetPhysicalDeviceMemoryProperties)
   ILOAD(vkGetPhysicalDeviceFeatures2)
   ILOAD(vkGetPhysicalDeviceFormatProperties)
   ILOAD(vkCreateDevice)
   ILOAD(vkGetDeviceProcAddr)
   uint32_t n = 1;
   VkPhysicalDevice physical;
   CHECK(vkEnumeratePhysicalDevices(instance, &n, &physical));
   vkGetPhysicalDeviceMemoryProperties(physical, &mem_props);

   VkPhysicalDeviceRobustness2FeaturesEXT rob = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT};
   VkPhysicalDeviceVulkan13Features v13 = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .pNext = &rob};
   VkPhysicalDeviceFeatures2 feats = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
      .pNext = &v13};
   vkGetPhysicalDeviceFeatures2(physical, &feats);
   printf("IMGR robustBufferAccess2=%u robustImageAccess2=%u nullDescriptor=%u\n",
          rob.robustBufferAccess2, rob.robustImageAccess2, rob.nullDescriptor);
   VkPhysicalDeviceVulkan13Features on13 = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .pNext = &rob,
      .robustImageAccess = VK_TRUE, .maintenance4 = VK_TRUE};
   VkPhysicalDeviceFeatures2 on = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
      .pNext = &on13, .features = {.robustBufferAccess = VK_TRUE,
         .shaderStorageImageReadWithoutFormat = VK_TRUE,
         .shaderStorageImageWriteWithoutFormat = VK_TRUE,
         .shaderStorageImageExtendedFormats = VK_TRUE}};
   const char *ext = "VK_EXT_robustness2";
   float priority = 1.0f;
   VkDeviceQueueCreateInfo queue_info = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
      .queueCount = 1, .pQueuePriorities = &priority};
   VkDeviceCreateInfo device_info = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &on,
      .queueCreateInfoCount = 1, .pQueueCreateInfos = &queue_info,
      .enabledExtensionCount = 1, .ppEnabledExtensionNames = &ext};
   CHECK(vkCreateDevice(physical, &device_info, NULL, &device));
#define DLOAD(x) x = (PFN_##x)vkGetDeviceProcAddr(device, #x); \
   if (!x) { fprintf(stderr, "%s missing\n", #x); return 1; }
   FN(DLOAD)

   uint32_t (*out)[4];
   int32_t (*co)[4];
   uint8_t *pix, *tex;
   VkBuffer out_buf = buffer(MAXC * 16, (void **)&out);
   VkBuffer co_buf = buffer(MAXC * 16, (void **)&co);
   const size_t pix_size = 4 << 20;
   VkBuffer pix_buf = buffer(pix_size, (void **)&pix);
   VkBuffer tex_buf = buffer(BUF_BYTES, (void **)&tex);

   VkDescriptorPoolSize sizes[] = {
      {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1},
      {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1}, {VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1},
      {VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, 1}};
   VkDescriptorPoolCreateInfo pool_info = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
      .maxSets = 1, .poolSizeCount = 5, .pPoolSizes = sizes};
   VkDescriptorPool pool;
   CHECK(vkCreateDescriptorPool(device, &pool_info, NULL, &pool));
   VkCommandPoolCreateInfo cp_info = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
   VkCommandPool cp;
   CHECK(vkCreateCommandPool(device, &cp_info, NULL, &cp));
   VkCommandBufferAllocateInfo cb_info = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool = cp, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1};
   VkCommandBuffer cmd;
   CHECK(vkAllocateCommandBuffers(device, &cb_info, &cmd));
   VkQueue queue;
   vkGetDeviceQueue(device, 0, 0, &queue);
   VkFenceCreateInfo fence_info = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
   VkFence fence;
   CHECK(vkCreateFence(device, &fence_info, NULL, &fence));

   unsigned failed = 0, cases = 0;
   for (unsigned s = 0; s < sizeof(shaders) / sizeof(shaders[0]); s++)
   for (unsigned fi = 0; fi < NF; fi++)
   for (int linear = 0; linear < 2; linear++) {
      const int dim = shaders[s].dim, op = shaders[s].op;
      const struct fmt *f = &fmts[fi];
      if (f->uint != shaders[s].is_uint || (op == 2 && f->f != VK_FORMAT_R32_UINT) ||
          (linear && dim != 2))
         continue;
      const VkFormatFeatureFlags need = op == 3 ? VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT
                                                : VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT;
      const VkFormatFeatureFlags bneed = op == 3 ? VK_FORMAT_FEATURE_UNIFORM_TEXEL_BUFFER_BIT
                                                 : VK_FORMAT_FEATURE_STORAGE_TEXEL_BUFFER_BIT;
      VkFormatProperties fp;
      vkGetPhysicalDeviceFormatProperties(physical, f->f, &fp);
      if (dim == 5 ? !(fp.bufferFeatures & bneed)
                   : !((linear ? fp.linearTilingFeatures : fp.optimalTilingFeatures) & need)) {
         printf("IMGR %-8s %-8s %-6s %s SKIP\n", dims[dim], f->name, ops[op], linear ? "lin" : "opt");
         continue;
      }

      const int buf = dim == 5, ms = dim == 6, d3 = dim == 3;
      const int levels = buf || ms || linear ? 1 : LEVELS;
      const int base_level = levels > 1 ? BASE_LEVEL : 0, vlevels = op == 3 && levels > 1 ? 2 : 1;
      const int layers = buf || d3 || linear ? 1 : LAYERS;
      const int base_layer = layers > 1 ? BASE_LAYER : 0;
      const int vlayers = dim == 4 ? 3 : dim == 7 ? 6 : 1;
      const int w0 = dim == 7 ? W0 : W0, h0 = dim == 1 ? 1 : dim == 7 ? W0 : H0, dd = d3 ? D0 : 1;
      const int lim[3] = {buf ? BUF_N : w0 >> base_level, buf || dim == 1 ? 1 : h0 >> base_level,
                          d3 ? dd >> base_level : vlayers};

      VkDescriptorType type = buf ? (op == 3 ? VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER
                                             : VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER)
                                  : (op == 3 ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE
                                             : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);
      VkImage image = VK_NULL_HANDLE;
      VkImageView view = VK_NULL_HANDLE;
      VkBufferView bview = VK_NULL_HANDLE;
      VkDeviceMemory memory = VK_NULL_HANDLE;
      if (buf) {
         for (int i = 0; i < BUF_BYTES; i++)
            tex[i] = f->one[i % f->bytes];
         VkBufferViewCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO,
            .buffer = tex_buf, .format = f->f, .offset = BUF_OFF, .range = BUF_N * f->bytes};
         CHECK(vkCreateBufferView(device, &bi, NULL, &bview));
      } else {
         VkImageCreateInfo ii = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
            .flags = dim == 7 ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0,
            .imageType = dim == 1 ? VK_IMAGE_TYPE_1D : d3 ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D,
            .format = f->f, .extent = {w0, h0, dd}, .mipLevels = levels, .arrayLayers = layers,
            .samples = ms ? VK_SAMPLE_COUNT_4_BIT : VK_SAMPLE_COUNT_1_BIT,
            .tiling = linear ? VK_IMAGE_TILING_LINEAR : VK_IMAGE_TILING_OPTIMAL,
            .usage = (op == 3 ? VK_IMAGE_USAGE_SAMPLED_BIT : VK_IMAGE_USAGE_STORAGE_BIT) |
                     (ms ? VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT : 0) |
                     VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
         CHECK(vkCreateImage(device, &ii, NULL, &image));
         VkMemoryRequirements req;
         vkGetImageMemoryRequirements(device, image, &req);
         memory = mem(req, 0);
         CHECK(vkBindImageMemory(device, image, memory, 0));
         static const VkImageViewType vt[] = {0, VK_IMAGE_VIEW_TYPE_1D, VK_IMAGE_VIEW_TYPE_2D,
            VK_IMAGE_VIEW_TYPE_3D, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 0, VK_IMAGE_VIEW_TYPE_2D,
            VK_IMAGE_VIEW_TYPE_CUBE};
         VkImageViewCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = image, .viewType = vt[dim], .format = f->f,
            .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, base_level, vlevels, base_layer,
                                 vlayers}};
         CHECK(vkCreateImageView(device, &vi, NULL, &view));
      }

      /* the coordinates */
      const int32_t far[] = {-1, -2, -7, 255, 256, 4096, 16384, 32767, 32768, 65535, 65536, 65537,
                             65536 + 5, -65536, -65535, 131072 + 3, 0x1000000, 0x1000002,
                             0x40000000, 0x7fffffff, INT32_MIN, INT32_MIN + 1};
      const unsigned nfar = sizeof(far) / 4;
      uint32_t nc = 0;
#define ADD(a, b, c, d) do { co[nc][0] = a; co[nc][1] = b; co[nc][2] = c; co[nc++][3] = d; } while (0)
      if (op == 4)
         ADD(0, 0, 0, 0);
      else {
         for (int z = 0; z < lim[2]; z += lim[2] > 2 ? lim[2] / 2 : 1)
            for (int y = 0; y < lim[1]; y += 3)
               for (int x = 0; x < lim[0]; x += 2)
                  ADD(x, y, z, 0);
         for (int ax = 0; ax < 3; ax++) {
            if ((ax == 1 && (buf || dim == 1)) || (ax == 2 && !d3 && vlayers == 1))
               continue;
            for (unsigned i = 0; i < nfar + 6; i++) {
               int32_t v = i < 6 ? lim[ax] + (int)i : far[i - 6];
               if (v >= 0 && v < lim[ax])
                  continue;
               for (int k = 0; k < 3; k++) {
                  int32_t c[3] = {k % lim[0], k % lim[1], k % lim[2]};
                  c[ax] = v;
                  ADD(c[0], c[1], c[2], 0);
               }
            }
         }
         if (op == 3 && !buf) {
            /* levels, or samples */
            static const int32_t lod[] = {1, 2, 3, 4, 5, 15, 16, 17, 31, 32, 33, 64, 255, 256, 257,
                                          65536, 0x1000000, 0x7fffffff, -1, -2, -16, -256, INT32_MIN};
            for (unsigned i = 0; i < sizeof(lod) / 4; i++)
               for (int k = 0; k < 4; k++)
                  ADD(k, k % lim[1], k % lim[2], lod[i]);
            if (vlevels > 1) /* inside level 0 and not level 1 */
               for (int k = 0; k < 4; k++)
                  ADD((lim[0] >> 1) + k, 0, 0, 1);
         }
      }

      VkDescriptorSetLayoutBinding bindings[3] = {
         {0, type, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL},
         {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL},
         {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL}};
      VkDescriptorSetLayoutCreateInfo set_info = {
         .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
         .bindingCount = 3, .pBindings = bindings};
      VkDescriptorSetLayout set_layout;
      CHECK(vkCreateDescriptorSetLayout(device, &set_info, NULL, &set_layout));
      VkPipelineLayoutCreateInfo layout_info = {
         .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
         .setLayoutCount = 1, .pSetLayouts = &set_layout};
      VkPipelineLayout layout;
      CHECK(vkCreatePipelineLayout(device, &layout_info, NULL, &layout));
      VkShaderModuleCreateInfo module_info = {
         .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
         .codeSize = shaders[s].size, .pCode = shaders[s].code};
      VkShaderModule module;
      CHECK(vkCreateShaderModule(device, &module_info, NULL, &module));
      VkComputePipelineCreateInfo pi = {.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
         .stage = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                   .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = module, .pName = "main"},
         .layout = layout};
      VkPipeline pipeline;
      CHECK(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pi, NULL, &pipeline));
      CHECK(vkResetDescriptorPool(device, pool, 0));
      VkDescriptorSetAllocateInfo ds_info = {
         .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
         .descriptorPool = pool, .descriptorSetCount = 1, .pSetLayouts = &set_layout};
      VkDescriptorSet set;
      CHECK(vkAllocateDescriptorSets(device, &ds_info, &set));
      VkDescriptorImageInfo dii = {.imageView = view, .imageLayout = VK_IMAGE_LAYOUT_GENERAL};
      VkDescriptorBufferInfo dbi[2] = {{out_buf, 0, VK_WHOLE_SIZE}, {co_buf, 0, VK_WHOLE_SIZE}};
      VkWriteDescriptorSet wr[2] = {
         {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .descriptorCount = 1,
          .descriptorType = type, .pImageInfo = &dii, .pTexelBufferView = &bview},
         {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .dstBinding = 1,
          .descriptorCount = 2, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
          .pBufferInfo = dbi}};
      vkUpdateDescriptorSets(device, 2, wr, 0, NULL);
      memset(out, 0x77, MAXC * 16);
      memset(pix, 0, pix_size);

      CHECK(vkResetCommandPool(device, cp, 0));
      VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
      CHECK(vkBeginCommandBuffer(cmd, &begin));
      const VkImageSubresourceRange all = {VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, layers};
      const VkMemoryBarrier mb = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
         .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT,
         .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
#define BARRIER() vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, \
         VK_PIPELINE_STAGE_ALL_COMMANDS_BIT | VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL)
      if (!buf) {
         VkImageMemoryBarrier ib = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
            .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .newLayout = VK_IMAGE_LAYOUT_GENERAL,
            .image = image, .subresourceRange = all};
         vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                              VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &ib);
         VkClearColorValue one;
         for (int i = 0; i < 4; i++)
            if (f->uint) one.uint32[i] = 1; else one.float32[i] = 1.0f;
         vkCmdClearColorImage(cmd, image, VK_IMAGE_LAYOUT_GENERAL, &one, 1, &all);
         BARRIER();
      }
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &set, 0, NULL);
      vkCmdDispatch(cmd, nc, 1, 1);
      BARRIER();
      size_t at[LEVELS], total = 0;
      const int check_writes = op == 1 || op == 2;
      if (check_writes && !buf) {
         for (int l = 0; l < levels; l++) {
            VkBufferImageCopy r = {.bufferOffset = total,
               .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, l, 0, layers},
               .imageExtent = {w0 >> l, h0 >> l ? h0 >> l : 1, dd >> l ? dd >> l : 1}};
            at[l] = total;
            total += (size_t)r.imageExtent.width * r.imageExtent.height * r.imageExtent.depth *
                     layers * f->bytes;
            total = (total + 63) & ~(size_t)63;
            vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_GENERAL, pix_buf, 1, &r);
         }
         BARRIER();
      }
      CHECK(vkEndCommandBuffer(cmd));
      VkSubmitInfo submit = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1,
         .pCommandBuffers = &cmd};
      CHECK(vkQueueSubmit(queue, 1, &submit, fence));
      CHECK(vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_C(5000000000)));
      CHECK(vkResetFences(device, 1, &fence));

      unsigned in_bad = 0, oob_bad = 0, raw = 0, spill = 0, miss = 0;
      const uint32_t one = f->uint ? 1 : 0x3f800000;
      const int comps = op == 2 ? 4 : f->comps;
      if (op == 4) {
         const int32_t *o = (const int32_t *)out[0];
         const int nd = dim == 1 || buf ? 1 : d3 || dim == 4 ? 3 : 2;
         for (int i = 0; i < nd; i++)
            in_bad += o[i] != lim[i];
         if (in_bad)
            printf("  size %d %d %d, asked for %d %d %d\n", o[0], o[1], o[2], lim[0], lim[1], lim[2]);
      } else if (op != 1) {
         for (uint32_t i = 0; i < nc; i++) {
            const int32_t *c = co[i];
            const int lod = ms || buf ? 0 : c[3];
            int in = lod >= 0 && lod < vlevels && (!ms || (c[3] >= 0 && c[3] < 4));
            for (int a = 0; a < 3; a++) {
               int l = in ? (a == 2 && !d3 ? lim[2] : lim[a] >> lod ? lim[a] >> lod : 1) : 0;
               in = in && c[a] >= 0 && c[a] < l;
            }
            int bad = 0;
            for (int k = 0; k < 4; k++) {
               const uint32_t want = op == 2 ? (in && !k) : k < comps ? (in ? one : 0)
                                                          : k == 3 ? one : 0;
               bad |= out[i][k] != want;
            }
            in_bad += in && bad;
            oob_bad += !in && bad;
            raw += !in && bad && out[i][0] == one;
            if (bad && verbose)
               printf("  %s %d %d %d %d: %08x %08x %08x %08x\n", in ? "in" : "oob", c[0], c[1], c[2],
                      c[3], out[i][0], out[i][1], out[i][2], out[i][3]);
         }
      }
      if (check_writes) {
         /* what the memory should hold: ones, and at the coordinates inside what was written */
         const uint8_t *got = buf ? tex : pix;
         static uint8_t want[4 << 20];
         memset(want, 0, sizeof(want));
         if (buf) {
            for (int i = 0; i < BUF_BYTES; i++)
               want[i] = f->one[i % f->bytes];
            total = BUF_BYTES;
         } else {
            for (int l = 0; l < levels; l++) {
               const size_t texels = (size_t)(w0 >> l) * (h0 >> l ? h0 >> l : 1) *
                                     (dd >> l ? dd >> l : 1) * layers;
               for (size_t i = 0; i < texels * f->bytes; i++)
                  want[at[l] + i] = f->one[i % f->bytes];
            }
         }
         static uint8_t touched[4 << 20];
         memset(touched, 0, sizeof(touched));
         for (uint32_t i = 0; i < nc; i++) {
            const int32_t *c = co[i];
            if (c[0] < 0 || c[0] >= lim[0] || c[1] < 0 || c[1] >= lim[1] || c[2] < 0 || c[2] >= lim[2])
               continue;
            const size_t p = buf ? BUF_OFF + (size_t)c[0] * f->bytes
                                 : at[base_level] + (((size_t)(c[2] + base_layer) * lim[1] + c[1]) *
                                                     lim[0] + c[0]) * f->bytes;
            for (int b = 0; b < f->bytes; b++) {
               want[p + b] = !f->uint ? 0 : op == 2 ? f->one[b] + (b ? 0 : 3) : f->one[b] ? 3 : 0;
               touched[p + b] = 1;
            }
         }
         for (size_t i = 0; i < total; i++) {
            if (got[i] == want[i])
               continue;
            if (touched[i]) miss++; else spill++;
         }
      }
      cases++;
      const int bad = in_bad || oob_bad || spill || miss;
      failed += bad;
      if (bad || verbose)
         printf("IMGR %-8s %-8s %-6s %s n=%u in=%u oob=%u raw=%u spill=%u miss=%u\n", dims[dim],
                f->name, ops[op], linear ? "lin" : "opt", nc, in_bad, oob_bad, raw, spill, miss);

      vkDestroyPipeline(device, pipeline, NULL);
      vkDestroyShaderModule(device, module, NULL);
      vkDestroyPipelineLayout(device, layout, NULL);
      vkDestroyDescriptorSetLayout(device, set_layout, NULL);
      if (buf) {
         vkDestroyBufferView(device, bview, NULL);
      } else {
         vkDestroyImageView(device, view, NULL);
         vkDestroyImage(device, image, NULL);
         vkFreeMemory(device, memory, NULL);
      }
   }
   printf("IMGR_RESULT %s cases=%u failed=%u\n", failed ? "FAIL" : "PASS", cases, failed);
   return !!failed;
}
