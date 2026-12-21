/* VK_ARM_data_graph_optical_flow: what the fixed-function optical flow costs and whether its vectors are right.
 *
 * usage: vulkan_optflow driver.so                                  list the queues, operations, sizes and formats
 *        vulkan_optflow driver.so W H r8|rgba8 GRID LEVEL [COUNT [DX DY]]
 * GRID 1, 2, 4 or 8 (pixels per vector), LEVEL 1 slow, 2 medium, 3 fast. The reference image is the input moved by
 * (DX, DY) pixels (default 12 -5). Prints the GPU time per dispatch (timestamps, when the queue has them), the wall time
 * of a submission of COUNT dispatches, and the median vector with the share of vectors within half a pixel of it.
 */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(call) do { VkResult r = (call); if (r != VK_SUCCESS) { \
   fprintf(stderr, "%s failed: %d\n", #call, r); return 1; } } while (0)
#define LOAD(name) PFN_##name name = (PFN_##name)get(instance, #name); \
   if (!name) { fprintf(stderr, "%s missing\n", #name); return 1; }
#define ARRAY(a) (uint32_t)(sizeof(a) / sizeof((a)[0]))

static double
now_ms(void)
{
   struct timespec ts;
   clock_gettime(CLOCK_MONOTONIC, &ts);
   return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

static float
half(uint16_t h)
{
   int e = (h >> 10) & 31, m = h & 1023;
   float v = e == 0 ? ldexpf(m, -24) : e == 31 ? NAN : ldexpf(m + 1024, e - 25);
   return h & 0x8000 ? -v : v;
}

static int
cmp_float(const void *a, const void *b)
{
   float x = *(const float *)a, y = *(const float *)b;
   return (x > y) - (x < y);
}

/* The driver's own messages (VK_EXT_debug_utils), the only place it says why a pipeline fails. */
static VKAPI_ATTR VkBool32 VKAPI_CALL
debug_message(VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT type,
              const VkDebugUtilsMessengerCallbackDataEXT *data, void *user)
{
   (void)user;
   printf("DEBUG 0x%x 0x%x %s: %s\n", severity, type, data->pMessageIdName ? data->pMessageIdName : "-",
          data->pMessage ? data->pMessage : "");
   return VK_FALSE;
}

static uint32_t
hash(uint32_t x, uint32_t y)
{
   uint32_t h = x * 374761393u + y * 668265263u;
   h = (h ^ (h >> 13)) * 1274126177u;
   return h ^ (h >> 16);
}

/* Smooth noise of three sizes: structure for a motion search at every level of a pyramid. */
static uint8_t
noise(int x, int y)
{
   float sum = 0, weight = 0;
   static const int cell[3] = {64, 16, 5};
   static const float amp[3] = {1.0f, 0.8f, 0.5f};
   x += 4096; y += 4096;
   for (int o = 0; o < 3; o++) {
      int c = cell[o], cx = x / c, cy = y / c;
      float fx = (float)(x % c) / c, fy = (float)(y % c) / c;
      fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
      float a = hash(cx, cy + o * 7919) & 255, b = hash(cx + 1, cy + o * 7919) & 255;
      float d = hash(cx, cy + 1 + o * 7919) & 255, e = hash(cx + 1, cy + 1 + o * 7919) & 255;
      sum += amp[o] * ((a * (1 - fx) + b * fx) * (1 - fy) + (d * (1 - fx) + e * fx) * fy);
      weight += amp[o];
   }
   return (uint8_t)(sum / weight);
}

int
main(int argc, char **argv)
{
   setbuf(stdout, NULL);
   if (argc != 2 && argc < 7) {
      fprintf(stderr, "usage: %s driver [W H r8|rgba8 GRID LEVEL [COUNT [DX DY]]]\n", argv[0]);
      return 2;
   }
   const uint32_t w = argc > 2 ? strtoul(argv[2], NULL, 10) : 0, h = argc > 3 ? strtoul(argv[3], NULL, 10) : 0;
   const VkFormat format = argc > 4 && !strcmp(argv[4], "rgba8") ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_R8_UNORM;
   const uint32_t bpp = format == VK_FORMAT_R8_UNORM ? 1 : 4;
   const uint32_t grid = argc > 5 ? strtoul(argv[5], NULL, 10) : 4, level = argc > 6 ? strtoul(argv[6], NULL, 10) : 3;
   const uint32_t count = argc > 7 ? strtoul(argv[7], NULL, 10) : 8;
   const int dx = argc > 9 ? atoi(argv[8]) : 12, dy = argc > 9 ? atoi(argv[9]) : -5;
   /* Defaults follow Arm's own test (ARM-software/tracetooltests vulkan_data_graph_optical_flow.cpp): every image a
    * storage image, no processing engine on the pipeline, an optical flow cache on the session. OF_SAMPLED=1,
    * OF_ENGINE=1 and OF_NOCACHE=1 bring back what this test did before, one at a time. */
   const int sampled = getenv("OF_SAMPLED") != NULL, engine_on_pipeline = getenv("OF_ENGINE") != NULL;
   const int no_cache = getenv("OF_NOCACHE") != NULL;

   void *library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
   if (!library) { fprintf(stderr, "%s\n", dlerror()); return 1; }
   PFN_vkGetInstanceProcAddr get = dlsym(library, "vk_icdGetInstanceProcAddr");
   if (!get) get = dlsym(library, "vkGetInstanceProcAddr");
   PFN_vkCreateInstance create = NULL;
   if (!get) {
      hwvulkan_module_t *module = dlsym(library, HAL_MODULE_INFO_SYM_AS_STR);
      hwvulkan_device_t *hal = NULL;
      if (!module || module->common.methods->open(&module->common, HWVULKAN_DEVICE_0, (hw_device_t **)&hal))
         return 1;
      get = hal->GetInstanceProcAddr;
      create = hal->CreateInstance;
   }
   if (!create) create = (PFN_vkCreateInstance)get(NULL, "vkCreateInstance");
   VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
      .pApplicationName = "g2_optflow", .apiVersion = VK_API_VERSION_1_3};
   VkDebugUtilsMessengerCreateInfoEXT dmi = {.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
      .messageSeverity = 0x1111, .messageType = 0xf, .pfnUserCallback = debug_message};
   const char *iexts[] = {VK_EXT_DEBUG_UTILS_EXTENSION_NAME};
   VkInstanceCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pNext = &dmi, .pApplicationInfo = &app,
      .enabledExtensionCount = 1, .ppEnabledExtensionNames = iexts};
   VkInstance instance;
   if (create(&ici, NULL, &instance) != VK_SUCCESS) {
      printf("no VK_EXT_debug_utils\n");
      ici.pNext = NULL; ici.enabledExtensionCount = 0;
      CHECK(create(&ici, NULL, &instance));
   } else {
      PFN_vkCreateDebugUtilsMessengerEXT messenger_create = (void *)get(instance, "vkCreateDebugUtilsMessengerEXT");
      VkDebugUtilsMessengerEXT messenger;
      if (messenger_create) messenger_create(instance, &dmi, NULL, &messenger);
   }
   LOAD(vkEnumeratePhysicalDevices); LOAD(vkGetPhysicalDeviceMemoryProperties);
   LOAD(vkGetPhysicalDeviceProperties2); LOAD(vkGetPhysicalDeviceFeatures2); LOAD(vkGetDeviceProcAddr);
   LOAD(vkGetPhysicalDeviceQueueFamilyProperties); LOAD(vkCreateDevice);
   LOAD(vkGetPhysicalDeviceQueueFamilyDataGraphPropertiesARM);
   LOAD(vkGetPhysicalDeviceQueueFamilyDataGraphOpticalFlowImageFormatsARM);
   PFN_vkGetPhysicalDeviceQueueFamilyDataGraphEngineOperationPropertiesARM op_props =
      (void *)get(instance, "vkGetPhysicalDeviceQueueFamilyDataGraphEngineOperationPropertiesARM");

   uint32_t n = 1;
   VkPhysicalDevice physical;
   CHECK(vkEnumeratePhysicalDevices(instance, &n, &physical));
   VkPhysicalDeviceProperties2 p2 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
   vkGetPhysicalDeviceProperties2(physical, &p2);
   VkPhysicalDeviceDataGraphOpticalFlowFeaturesARM fo = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DATA_GRAPH_OPTICAL_FLOW_FEATURES_ARM};
   VkPhysicalDeviceDataGraphFeaturesARM fg = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DATA_GRAPH_FEATURES_ARM, .pNext = &fo};
   VkPhysicalDeviceFeatures2 f2 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &fg};
   vkGetPhysicalDeviceFeatures2(physical, &f2);
   printf("DEVICE %s dataGraph %u opticalFlow %u\n", p2.properties.deviceName, fg.dataGraph, fo.dataGraphOpticalFlow);

   VkQueueFamilyProperties qf[16];
   uint32_t n_qf = 16;
   vkGetPhysicalDeviceQueueFamilyProperties(physical, &n_qf, qf);
   uint32_t flow_family = ~0u, copy_family = ~0u;
   VkQueueFamilyDataGraphPropertiesARM flow_op = {0};
   for (uint32_t q = 0; q < n_qf; q++) {
      printf("QUEUE %u flags 0x%x count %u timestampBits %u\n", q, qf[q].queueFlags, qf[q].queueCount,
             qf[q].timestampValidBits);
      if (copy_family == ~0u && (qf[q].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT))) copy_family = q;
      if (!(qf[q].queueFlags & VK_QUEUE_DATA_GRAPH_BIT_ARM)) continue;
      VkQueueFamilyDataGraphPropertiesARM op[32];
      uint32_t n_op = ARRAY(op);
      for (uint32_t i = 0; i < n_op; i++)
         op[i] = (VkQueueFamilyDataGraphPropertiesARM){.sType = VK_STRUCTURE_TYPE_QUEUE_FAMILY_DATA_GRAPH_PROPERTIES_ARM};
      CHECK(vkGetPhysicalDeviceQueueFamilyDataGraphPropertiesARM(physical, q, &n_op, op));
      for (uint32_t i = 0; i < n_op; i++) {
         printf("  op %s version %u type %d engine %d foreign %u\n", op[i].operation.name, op[i].operation.version,
                op[i].operation.operationType, op[i].engine.type, op[i].engine.isForeign);
         if (op[i].operation.operationType != VK_PHYSICAL_DEVICE_DATA_GRAPH_OPERATION_TYPE_OPTICAL_FLOW_ARM) continue;
         if (flow_family == ~0u) { flow_family = q; flow_op = op[i]; flow_op.pNext = NULL; }
         VkQueueFamilyDataGraphOpticalFlowPropertiesARM of = {
            .sType = VK_STRUCTURE_TYPE_QUEUE_FAMILY_DATA_GRAPH_OPTICAL_FLOW_PROPERTIES_ARM};
         if (op_props && op_props(physical, q, &op[i], (VkBaseOutStructure *)&of) == VK_SUCCESS)
            printf("  flow grids 0x%x hint grids 0x%x hint %u cost %u size %ux%u..%ux%u\n", of.supportedOutputGridSizes,
                   of.supportedHintGridSizes, of.hintSupported, of.costSupported, of.minWidth, of.minHeight,
                   of.maxWidth, of.maxHeight);
         for (uint32_t u = 1; u <= 8; u <<= 1) {
            VkDataGraphOpticalFlowImageFormatInfoARM fi = {
               .sType = VK_STRUCTURE_TYPE_DATA_GRAPH_OPTICAL_FLOW_IMAGE_FORMAT_INFO_ARM, .usage = u};
            VkDataGraphOpticalFlowImageFormatPropertiesARM fp[32];
            uint32_t n_fp = ARRAY(fp);
            for (uint32_t k = 0; k < n_fp; k++)
               fp[k] = (VkDataGraphOpticalFlowImageFormatPropertiesARM){
                  .sType = VK_STRUCTURE_TYPE_DATA_GRAPH_OPTICAL_FLOW_IMAGE_FORMAT_PROPERTIES_ARM};
            VkResult r = vkGetPhysicalDeviceQueueFamilyDataGraphOpticalFlowImageFormatsARM(physical, q, &op[i], &fi,
                                                                                           &n_fp, fp);
            printf("  usage %u (%d):", u, r);
            for (uint32_t k = 0; r >= 0 && k < n_fp; k++) printf(" %d", fp[k].format);
            printf("\n");
         }
      }
   }
   if (argc == 2) return 0;
   if (flow_family == ~0u || copy_family == ~0u) { fprintf(stderr, "no optical flow\n"); return 3; }

   /* The device: one queue of each family, the same one when it does both. */
   const int one = flow_family == copy_family;
   float priority = 1;
   VkPhysicalDeviceDataGraphProcessingEngineARM engine = flow_op.engine;
   VkDataGraphProcessingEngineCreateInfoARM eci = {
      .sType = VK_STRUCTURE_TYPE_DATA_GRAPH_PROCESSING_ENGINE_CREATE_INFO_ARM,
      .processingEngineCount = 1, .pProcessingEngines = &engine};
   const void *engine_chain = engine.type == VK_PHYSICAL_DEVICE_DATA_GRAPH_PROCESSING_ENGINE_TYPE_DEFAULT_ARM ? NULL : &eci;
   VkDeviceQueueCreateInfo qci[2] = {
      {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .pNext = engine_chain, .queueFamilyIndex = flow_family,
       .queueCount = 1, .pQueuePriorities = &priority},
      {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = copy_family, .queueCount = 1,
       .pQueuePriorities = &priority}};
   VkPhysicalDeviceVulkan13Features f13 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
      .synchronization2 = VK_TRUE, .maintenance4 = VK_TRUE};
   VkPhysicalDeviceTensorFeaturesARM ft = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TENSOR_FEATURES_ARM,
      .pNext = &f13, .tensors = VK_TRUE};
   fo = (VkPhysicalDeviceDataGraphOpticalFlowFeaturesARM){
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DATA_GRAPH_OPTICAL_FLOW_FEATURES_ARM, .pNext = &ft,
      .dataGraphOpticalFlow = VK_TRUE};
   fg = (VkPhysicalDeviceDataGraphFeaturesARM){.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DATA_GRAPH_FEATURES_ARM,
      .pNext = &fo, .dataGraph = VK_TRUE};
   const char *exts[] = {VK_ARM_TENSORS_EXTENSION_NAME, VK_ARM_DATA_GRAPH_EXTENSION_NAME,
                         VK_ARM_DATA_GRAPH_OPTICAL_FLOW_EXTENSION_NAME, VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME};
   VkDeviceCreateInfo dci = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &fg,
      .queueCreateInfoCount = one ? 1 : 2, .pQueueCreateInfos = qci, .enabledExtensionCount = ARRAY(exts),
      .ppEnabledExtensionNames = exts};
   VkDevice device;
   CHECK(vkCreateDevice(physical, &dci, NULL, &device));
#define DEV(name) PFN_##name name = (PFN_##name)vkGetDeviceProcAddr(device, #name); \
   if (!name) { fprintf(stderr, "%s missing\n", #name); return 1; }
   DEV(vkGetDeviceQueue); DEV(vkCreateBuffer); DEV(vkGetBufferMemoryRequirements); DEV(vkAllocateMemory);
   DEV(vkBindBufferMemory); DEV(vkMapMemory); DEV(vkCreateImage); DEV(vkGetImageMemoryRequirements);
   DEV(vkBindImageMemory); DEV(vkCreateImageView); DEV(vkCreateCommandPool); DEV(vkAllocateCommandBuffers);
   DEV(vkBeginCommandBuffer); DEV(vkEndCommandBuffer); DEV(vkCmdPipelineBarrier2); DEV(vkCmdCopyBufferToImage);
   DEV(vkCmdCopyImageToBuffer); DEV(vkQueueSubmit); DEV(vkCreateFence); DEV(vkWaitForFences);
   DEV(vkCreateDescriptorSetLayout); DEV(vkCreatePipelineLayout); DEV(vkCreateDescriptorPool);
   DEV(vkAllocateDescriptorSets); DEV(vkUpdateDescriptorSets); DEV(vkCmdBindPipeline); DEV(vkCmdBindDescriptorSets);
   DEV(vkCreateQueryPool); DEV(vkCmdResetQueryPool); DEV(vkCmdWriteTimestamp2); DEV(vkGetQueryPoolResults);
   DEV(vkCreateDataGraphPipelinesARM); DEV(vkCreateDataGraphPipelineSessionARM); DEV(vkCmdDispatchDataGraphARM);
   DEV(vkGetDataGraphPipelineSessionBindPointRequirementsARM); DEV(vkGetDataGraphPipelineSessionMemoryRequirementsARM);
   DEV(vkBindDataGraphPipelineSessionMemoryARM); DEV(vkDeviceWaitIdle); DEV(vkResetFences);
   VkQueue flow_queue, copy_queue;
   vkGetDeviceQueue(device, flow_family, 0, &flow_queue);
   vkGetDeviceQueue(device, copy_family, 0, &copy_queue);
   VkPhysicalDeviceMemoryProperties mp;
   vkGetPhysicalDeviceMemoryProperties(physical, &mp);
   const VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
#define ALLOC(req, flags, out) do { \
      uint32_t t_ = 0; \
      while (t_ < mp.memoryTypeCount && (!((req).memoryTypeBits >> t_ & 1) || \
             (mp.memoryTypes[t_].propertyFlags & (flags)) != (flags) || \
             (mp.memoryTypes[t_].propertyFlags & (VK_MEMORY_PROPERTY_PROTECTED_BIT | VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT)))) t_++; \
      if (t_ == mp.memoryTypeCount) { fprintf(stderr, "no memory type\n"); return 1; } \
      VkMemoryAllocateInfo mai_ = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = (req).size, \
         .memoryTypeIndex = t_}; \
      CHECK(vkAllocateMemory(device, &mai_, NULL, out)); } while (0)

   /* Images: input, reference, flow. */
   const uint32_t fw = (w + grid - 1) / grid, fh = (h + grid - 1) / grid, families[2] = {flow_family, copy_family};
   const VkFormat formats[3] = {format, format, VK_FORMAT_R16G16_SFLOAT};
   const VkExtent3D extents[3] = {{w, h, 1}, {w, h, 1}, {fw, fh, 1}};
   VkImage image[3];
   VkImageView view[3];
   VkDeviceMemory memory;
   for (int i = 0; i < 3; i++) {
      VkDataGraphOpticalFlowImageFormatInfoARM fi = {
         .sType = VK_STRUCTURE_TYPE_DATA_GRAPH_OPTICAL_FLOW_IMAGE_FORMAT_INFO_ARM,
         .usage = i < 2 ? VK_DATA_GRAPH_OPTICAL_FLOW_IMAGE_USAGE_INPUT_BIT_ARM
                        : VK_DATA_GRAPH_OPTICAL_FLOW_IMAGE_USAGE_OUTPUT_BIT_ARM};
      VkImageCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .pNext = &fi, .imageType = VK_IMAGE_TYPE_2D,
         .format = formats[i], .extent = extents[i], .mipLevels = 1, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT,
         .tiling = VK_IMAGE_TILING_OPTIMAL,
         .usage = i < 2 ? VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT
                        : VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
         .sharingMode = one ? VK_SHARING_MODE_EXCLUSIVE : VK_SHARING_MODE_CONCURRENT,
         .queueFamilyIndexCount = one ? 0 : 2, .pQueueFamilyIndices = families};
      CHECK(vkCreateImage(device, &ci, NULL, &image[i]));
      VkMemoryRequirements mr;
      vkGetImageMemoryRequirements(device, image[i], &mr);
      ALLOC(mr, 0, &memory);
      CHECK(vkBindImageMemory(device, image[i], memory, 0));
      VkImageViewCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = image[i],
         .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = formats[i],
         .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
      CHECK(vkCreateImageView(device, &vi, NULL, &view[i]));
   }
   const VkDeviceSize image_size = (VkDeviceSize)w * h * bpp, flow_size = (VkDeviceSize)fw * fh * 4;
   VkBufferCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = 2 * image_size + flow_size,
      .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT};
   VkBuffer buffer;
   CHECK(vkCreateBuffer(device, &bi, NULL, &buffer));
   VkMemoryRequirements mr;
   vkGetBufferMemoryRequirements(device, buffer, &mr);
   ALLOC(mr, host, &memory);
   CHECK(vkBindBufferMemory(device, buffer, memory, 0));
   uint8_t *map;
   CHECK(vkMapMemory(device, memory, 0, VK_WHOLE_SIZE, 0, (void **)&map));
   for (uint32_t y = 0; y < h; y++)
      for (uint32_t x = 0; x < w; x++) {
         uint8_t a = noise(x, y), b = noise((int)x - dx, (int)y - dy);
         memset(map + ((VkDeviceSize)y * w + x) * bpp, a, bpp);
         memset(map + image_size + ((VkDeviceSize)y * w + x) * bpp, b, bpp);
      }

   /* The pipeline: a single optical flow node. */
   VkDescriptorSetLayoutBinding lb[3];
   for (uint32_t i = 0; i < 3; i++)
      lb[i] = (VkDescriptorSetLayoutBinding){.binding = i,
         .descriptorType = i < 2 && sampled ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
         .descriptorCount = 1, .stageFlags = VK_SHADER_STAGE_ALL};
   VkDescriptorSetLayoutCreateInfo li = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
      .bindingCount = 3, .pBindings = lb};
   VkDescriptorSetLayout set_layout;
   CHECK(vkCreateDescriptorSetLayout(device, &li, NULL, &set_layout));
   VkPipelineLayoutCreateInfo pli = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1,
      .pSetLayouts = &set_layout};
   VkPipelineLayout layout;
   CHECK(vkCreatePipelineLayout(device, &pli, NULL, &layout));
   static const VkDataGraphPipelineNodeConnectionTypeARM type[3] = {
      VK_DATA_GRAPH_PIPELINE_NODE_CONNECTION_TYPE_OPTICAL_FLOW_INPUT_ARM,
      VK_DATA_GRAPH_PIPELINE_NODE_CONNECTION_TYPE_OPTICAL_FLOW_REFERENCE_ARM,
      VK_DATA_GRAPH_PIPELINE_NODE_CONNECTION_TYPE_OPTICAL_FLOW_FLOW_VECTOR_ARM};
   VkDataGraphPipelineSingleNodeConnectionARM conn[3];
   VkDataGraphPipelineResourceInfoImageLayoutARM rl[3];
   VkDataGraphPipelineResourceInfoARM ri[3];
   for (uint32_t i = 0; i < 3; i++) {
      conn[i] = (VkDataGraphPipelineSingleNodeConnectionARM){
         .sType = VK_STRUCTURE_TYPE_DATA_GRAPH_PIPELINE_SINGLE_NODE_CONNECTION_ARM, .binding = i, .connection = type[i]};
      rl[i] = (VkDataGraphPipelineResourceInfoImageLayoutARM){
         .sType = VK_STRUCTURE_TYPE_DATA_GRAPH_PIPELINE_RESOURCE_INFO_IMAGE_LAYOUT_ARM, .layout = VK_IMAGE_LAYOUT_GENERAL};
      ri[i] = (VkDataGraphPipelineResourceInfoARM){
         .sType = VK_STRUCTURE_TYPE_DATA_GRAPH_PIPELINE_RESOURCE_INFO_ARM, .pNext = &rl[i], .binding = i};
   }
   VkDataGraphPipelineOpticalFlowCreateInfoARM oci = {
      .sType = VK_STRUCTURE_TYPE_DATA_GRAPH_PIPELINE_OPTICAL_FLOW_CREATE_INFO_ARM, .width = w, .height = h,
      .imageFormat = format, .flowVectorFormat = VK_FORMAT_R16G16_SFLOAT, .costFormat = VK_FORMAT_UNDEFINED,
      .outputGridSize = grid, .performanceLevel = level};
   VkDataGraphPipelineSingleNodeCreateInfoARM sni = {
      .sType = VK_STRUCTURE_TYPE_DATA_GRAPH_PIPELINE_SINGLE_NODE_CREATE_INFO_ARM, .pNext = &oci,
      .nodeType = VK_DATA_GRAPH_PIPELINE_NODE_TYPE_OPTICAL_FLOW_ARM, .connectionCount = 3, .pConnections = conn};
   VkDataGraphPipelineCreateInfoARM pci = {.sType = VK_STRUCTURE_TYPE_DATA_GRAPH_PIPELINE_CREATE_INFO_ARM,
      .pNext = &sni, .layout = layout, .resourceInfoCount = 3, .pResourceInfos = ri};
   if (engine_chain && engine_on_pipeline) { eci.pNext = oci.pNext; oci.pNext = &eci; }
   printf("PIPELINE engine %d foreign %u descriptors %s engine-on-pipeline %d session-cache %d\n", engine.type,
          engine.isForeign, sampled ? "sampled" : "storage", engine_on_pipeline, !no_cache);
   VkPipeline pipeline;
   CHECK(vkCreateDataGraphPipelinesARM(device, VK_NULL_HANDLE, VK_NULL_HANDLE, 1, &pci, NULL, &pipeline));
   VkDataGraphPipelineSessionCreateInfoARM sci = {
      .sType = VK_STRUCTURE_TYPE_DATA_GRAPH_PIPELINE_SESSION_CREATE_INFO_ARM,
      .flags = no_cache ? 0 : VK_DATA_GRAPH_PIPELINE_SESSION_CREATE_OPTICAL_FLOW_CACHE_BIT_ARM,
      .dataGraphPipeline = pipeline};
   VkDataGraphPipelineSessionARM session;
   CHECK(vkCreateDataGraphPipelineSessionARM(device, &sci, NULL, &session));
   VkDataGraphPipelineSessionBindPointRequirementsInfoARM bri = {
      .sType = VK_STRUCTURE_TYPE_DATA_GRAPH_PIPELINE_SESSION_BIND_POINT_REQUIREMENTS_INFO_ARM, .session = session};
   VkDataGraphPipelineSessionBindPointRequirementARM br[8];
   uint32_t n_br = ARRAY(br);
   for (uint32_t i = 0; i < n_br; i++)
      br[i] = (VkDataGraphPipelineSessionBindPointRequirementARM){
         .sType = VK_STRUCTURE_TYPE_DATA_GRAPH_PIPELINE_SESSION_BIND_POINT_REQUIREMENT_ARM};
   CHECK(vkGetDataGraphPipelineSessionBindPointRequirementsARM(device, &bri, &n_br, br));
   for (uint32_t i = 0; i < n_br; i++)
      for (uint32_t o = 0; o < br[i].numObjects; o++) {
         VkDataGraphPipelineSessionMemoryRequirementsInfoARM mri = {
            .sType = VK_STRUCTURE_TYPE_DATA_GRAPH_PIPELINE_SESSION_MEMORY_REQUIREMENTS_INFO_ARM, .session = session,
            .bindPoint = br[i].bindPoint, .objectIndex = o};
         VkMemoryRequirements2 m2 = {.sType = VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2};
         vkGetDataGraphPipelineSessionMemoryRequirementsARM(device, &mri, &m2);
         printf("SESSION bind point %d object %u: %llu bytes\n", br[i].bindPoint, o,
                (unsigned long long)m2.memoryRequirements.size);
         if (!m2.memoryRequirements.size) continue;
         ALLOC(m2.memoryRequirements, 0, &memory);
         VkBindDataGraphPipelineSessionMemoryInfoARM bm = {
            .sType = VK_STRUCTURE_TYPE_BIND_DATA_GRAPH_PIPELINE_SESSION_MEMORY_INFO_ARM, .session = session,
            .bindPoint = br[i].bindPoint, .objectIndex = o, .memory = memory};
         CHECK(vkBindDataGraphPipelineSessionMemoryARM(device, 1, &bm));
      }
   VkDescriptorPoolSize ps[2] = {{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, sampled ? 1 : 3}, {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 2}};
   VkDescriptorPoolCreateInfo dpi = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
      .pNext = NULL, .maxSets = 1, .poolSizeCount = sampled ? 2 : 1, .pPoolSizes = ps};
   VkDescriptorPool dpool;
   CHECK(vkCreateDescriptorPool(device, &dpi, NULL, &dpool));
   VkDescriptorSetAllocateInfo dai = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = dpool,
      .descriptorSetCount = 1, .pSetLayouts = &set_layout};
   VkDescriptorSet set;
   CHECK(vkAllocateDescriptorSets(device, &dai, &set));
   VkDescriptorImageInfo di[3];
   VkWriteDescriptorSet wr[3];
   for (uint32_t i = 0; i < 3; i++) {
      di[i] = (VkDescriptorImageInfo){.imageView = view[i], .imageLayout = VK_IMAGE_LAYOUT_GENERAL};
      wr[i] = (VkWriteDescriptorSet){.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .dstBinding = i,
         .descriptorCount = 1, .descriptorType = lb[i].descriptorType, .pImageInfo = &di[i]};
   }
   vkUpdateDescriptorSets(device, 3, wr, 0, NULL);

   /* Three command buffers: upload, flow, read back. */
   VkCommandPool pool[2];
   VkCommandBuffer cb[3];
   for (int i = 0; i < 2; i++) {
      VkCommandPoolCreateInfo cpi = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
         .queueFamilyIndex = i ? copy_family : flow_family};
      CHECK(vkCreateCommandPool(device, &cpi, NULL, &pool[i]));
   }
   for (int i = 0; i < 3; i++) {
      VkCommandBufferAllocateInfo cai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
         .commandPool = pool[i != 1], .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1};
      CHECK(vkAllocateCommandBuffers(device, &cai, &cb[i]));
   }
   VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
   const VkPipelineStageFlags2 all = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
   const VkAccessFlags2 rw = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
   VkMemoryBarrier2 mb = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, .srcStageMask = all, .srcAccessMask = rw,
      .dstStageMask = all, .dstAccessMask = rw};
   VkDependencyInfo full = {.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .memoryBarrierCount = 1, .pMemoryBarriers = &mb};
   VkImageMemoryBarrier2 ib[3];
   for (int i = 0; i < 3; i++)
      ib[i] = (VkImageMemoryBarrier2){.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, .srcStageMask = all,
         .dstStageMask = all, .dstAccessMask = rw, .newLayout = VK_IMAGE_LAYOUT_GENERAL,
         .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
         .image = image[i], .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
   VkDependencyInfo start = {.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .imageMemoryBarrierCount = 3,
      .pImageMemoryBarriers = ib};
   CHECK(vkBeginCommandBuffer(cb[0], &begin));
   vkCmdPipelineBarrier2(cb[0], &start);
   for (int i = 0; i < 2; i++) {
      VkBufferImageCopy c = {.bufferOffset = i * image_size, .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
         .imageExtent = extents[i]};
      vkCmdCopyBufferToImage(cb[0], buffer, image[i], VK_IMAGE_LAYOUT_GENERAL, 1, &c);
   }
   vkCmdPipelineBarrier2(cb[0], &full);
   CHECK(vkEndCommandBuffer(cb[0]));
   const int stamps = qf[flow_family].timestampValidBits != 0;
   VkQueryPool queries = VK_NULL_HANDLE;
   if (stamps) {
      VkQueryPoolCreateInfo qi = {.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
         .queryType = VK_QUERY_TYPE_TIMESTAMP, .queryCount = 2};
      CHECK(vkCreateQueryPool(device, &qi, NULL, &queries));
   }
   CHECK(vkBeginCommandBuffer(cb[1], &begin));
   if (stamps) {
      vkCmdResetQueryPool(cb[1], queries, 0, 2);
      vkCmdWriteTimestamp2(cb[1], all, queries, 0);
   }
   vkCmdBindPipeline(cb[1], VK_PIPELINE_BIND_POINT_DATA_GRAPH_ARM, pipeline);
   vkCmdBindDescriptorSets(cb[1], VK_PIPELINE_BIND_POINT_DATA_GRAPH_ARM, layout, 0, 1, &set, 0, NULL);
   VkDataGraphPipelineOpticalFlowDispatchInfoARM odi = {
      .sType = VK_STRUCTURE_TYPE_DATA_GRAPH_PIPELINE_OPTICAL_FLOW_DISPATCH_INFO_ARM,
      .flags = VK_DATA_GRAPH_OPTICAL_FLOW_EXECUTE_DISABLE_TEMPORAL_HINTS_BIT_ARM};
   VkDataGraphPipelineDispatchInfoARM ddi = {.sType = VK_STRUCTURE_TYPE_DATA_GRAPH_PIPELINE_DISPATCH_INFO_ARM,
      .pNext = &odi};
   for (uint32_t i = 0; i < count; i++) {
      vkCmdDispatchDataGraphARM(cb[1], session, &ddi);
      vkCmdPipelineBarrier2(cb[1], &full);
   }
   if (stamps) vkCmdWriteTimestamp2(cb[1], all, queries, 1);
   CHECK(vkEndCommandBuffer(cb[1]));
   CHECK(vkBeginCommandBuffer(cb[2], &begin));
   vkCmdPipelineBarrier2(cb[2], &full);
   VkBufferImageCopy back = {.bufferOffset = 2 * image_size, .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
      .imageExtent = extents[2]};
   vkCmdCopyImageToBuffer(cb[2], image[2], VK_IMAGE_LAYOUT_GENERAL, buffer, 1, &back);
   vkCmdPipelineBarrier2(cb[2], &full);
   CHECK(vkEndCommandBuffer(cb[2]));
   VkFenceCreateInfo fi = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
   VkFence fence;
   CHECK(vkCreateFence(device, &fi, NULL, &fence));
   double wall = 0;
   for (int i = 0; i < 3; i++) {
      VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb[i]};
      double t0 = now_ms();
      CHECK(vkQueueSubmit(i == 1 ? flow_queue : copy_queue, 1, &si, fence));
      CHECK(vkWaitForFences(device, 1, &fence, VK_TRUE, 5000000000ull));
      if (i == 1) wall = now_ms() - t0;
      CHECK(vkResetFences(device, 1, &fence));
   }
   double gpu = -1;
   if (stamps) {
      uint64_t t[2];
      CHECK(vkGetQueryPoolResults(device, queries, 0, 2, sizeof(t), t, 8, VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT));
      gpu = (double)(t[1] - t[0]) * p2.properties.limits.timestampPeriod / 1e6 / count;
   }

   /* Vectors whose block and target stay inside the picture. */
   const uint16_t *flow = (const uint16_t *)(map + 2 * image_size);
   float *fx = malloc(sizeof(float) * fw * fh), *fy = malloc(sizeof(float) * fw * fh);
   if (!fx || !fy) return 1;
   uint32_t k = 0, good = 0;
   const uint32_t edge = 64 / grid;
   for (uint32_t y = edge; y + edge < fh; y++)
      for (uint32_t x = edge; x + edge < fw; x++, k++) {
         fx[k] = half(flow[2 * (y * fw + x)]);
         fy[k] = half(flow[2 * (y * fw + x) + 1]);
      }
   for (uint32_t i = 0; i < k; i++)
      good += (fabsf(fx[i] - dx) < 0.5f && fabsf(fy[i] - dy) < 0.5f) || (fabsf(fx[i] + dx) < 0.5f && fabsf(fy[i] + dy) < 0.5f);
   qsort(fx, k, sizeof(float), cmp_float);
   qsort(fy, k, sizeof(float), cmp_float);
   printf("FLOW %ux%u %s grid %u level %u: gpu %.3f ms, wall %.3f ms each (%u dispatches); moved %d %d, median %.2f %.2f, "
          "within half a pixel %.1f%% of %u\n", w, h, bpp == 1 ? "r8" : "rgba8", grid, level, gpu, wall / count, count, dx, dy,
          k ? fx[k / 2] : NAN, k ? fy[k / 2] : NAN, k ? 100.0 * good / k : 0.0, k);
   CHECK(vkDeviceWaitIdle(device));
   return 0;
}
