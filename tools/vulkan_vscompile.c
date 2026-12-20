/* Compile-only: builds a graphics pipeline from a captured vertex module and a fragment module that reads its
 * outputs, and writes the pipeline cache, so that the machine code two drivers make of the same SPIR-V can be
 * compared (tools/analysis/mbs.py). Nothing is submitted to the GPU. Interface files: tools/analysis/vsmanifest.py.
 *
 * usage: vulkan_vscompile <driver.so> <vertex.spv> <fragment.spv> <interface.txt> <cache out>
 *   VSC_DYN_UBO=1  uniform buffers are UNIFORM_BUFFER_DYNAMIC
 *   VSC_VIEW_MASK=<n>  viewMask of the rendering (multiview)
 * Build: tools/vscompile-build.sh */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(call) do { VkResult r = (call); if (r != VK_SUCCESS) { \
   fprintf(stderr, "%s failed: %d\n", #call, r); return 1; } } while (0)
#define LOAD(name) PFN_##name name = (PFN_##name)get(instance, #name); \
   if (!name) { fprintf(stderr, "%s missing\n", #name); return 1; }
#define DLOAD(name) PFN_##name name = (PFN_##name)get_dev(device, #name); \
   if (!name) { fprintf(stderr, "%s missing\n", #name); return 1; }
#define MAX_SETS 8
#define MAX_BIND 64

static void *
read_file(const char *path, size_t *size)
{
   FILE *f = fopen(path, "rb");
   if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(1); }
   fseek(f, 0, SEEK_END);
   *size = ftell(f);
   rewind(f);
   void *p = malloc(*size + 1);
   if (fread(p, 1, *size, f) != *size) exit(1);
   ((char *)p)[*size] = 0;
   fclose(f);
   return p;
}

int
main(int argc, char **argv)
{
   if (argc < 6) { fprintf(stderr, "usage: see the source\n"); return 2; }
   void *library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
   if (!library) { fprintf(stderr, "%s\n", dlerror()); return 1; }
   PFN_vkGetInstanceProcAddr get = dlsym(library, "vk_icdGetInstanceProcAddr");
   PFN_vkCreateInstance create = NULL;


   if (!get) {
      hwvulkan_device_t *hal = NULL;
      hwvulkan_module_t *module = dlsym(library, HAL_MODULE_INFO_SYM_AS_STR);
      if (!module || module->common.methods->open(&module->common, HWVULKAN_DEVICE_0, (hw_device_t **)&hal))
         return 1;
      get = hal->GetInstanceProcAddr;
      create = hal->CreateInstance;
   }
   if (!create)
      create = (PFN_vkCreateInstance)get(NULL, "vkCreateInstance");
   VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "g2_vscompile",
      .apiVersion = VK_API_VERSION_1_3};
   VkInstanceCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
   VkInstance instance;
   CHECK(create(&ici, NULL, &instance));
   LOAD(vkEnumeratePhysicalDevices); LOAD(vkCreateDevice); LOAD(vkGetDeviceProcAddr); LOAD(vkGetPhysicalDeviceFeatures2);
   PFN_vkGetDeviceProcAddr get_dev = vkGetDeviceProcAddr;
   uint32_t n = 1;
   VkPhysicalDevice physical;
   CHECK(vkEnumeratePhysicalDevices(instance, &n, &physical));
   /* every core feature the driver has, robust access off as a baseline */
   VkPhysicalDeviceVulkan13Features f13 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
   VkPhysicalDeviceVulkan12Features f12 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, .pNext = &f13};
   VkPhysicalDeviceVulkan11Features f11 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES, .pNext = &f12};
   VkPhysicalDeviceFeatures2 f2 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &f11};
   vkGetPhysicalDeviceFeatures2(physical, &f2);
   f2.features.robustBufferAccess = VK_FALSE;
   f11.protectedMemory = VK_FALSE;
   f13.robustImageAccess = VK_FALSE;
   float priority = 1.0f;
   VkDeviceQueueCreateInfo qci = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &priority};
   VkDeviceCreateInfo dci = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &f2, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qci};
   VkDevice device;
   CHECK(vkCreateDevice(physical, &dci, NULL, &device));
   DLOAD(vkCreateShaderModule); DLOAD(vkCreateDescriptorSetLayout); DLOAD(vkCreatePipelineLayout);
   DLOAD(vkCreateGraphicsPipelines); DLOAD(vkCreatePipelineCache); DLOAD(vkGetPipelineCacheData);

   VkDescriptorSetLayoutBinding bind[MAX_SETS][MAX_BIND];
   uint32_t nbind[MAX_SETS] = {0}, nsets = 0, push = 0, nattr = 0;
   VkVertexInputAttributeDescription attr[32];
   char entry[128] = "main", line[256];
   FILE *f = fopen(argv[4], "r");
   if (!f) return 1;
   while (fgets(line, sizeof(line), f)) {
      uint32_t a, b, c, d;
      char t[16];
      if (sscanf(line, "e %127s", entry) == 1 && line[0] == 'e') continue;
      if (sscanf(line, "p %u", &a) == 1) { push = a; continue; }
      if (sscanf(line, "d %u %u %u %u", &a, &b, &c, &d) == 4) {
         if (a >= MAX_SETS || nbind[a] >= MAX_BIND) { fprintf(stderr, "too many bindings\n"); return 1; }
         if (getenv("VSC_DYN_UBO") && c == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER) c = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
         bind[a][nbind[a]++] = (VkDescriptorSetLayoutBinding){.binding = b, .descriptorType = c, .descriptorCount = d,
            .stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT};
         if (a + 1 > nsets) nsets = a + 1;
         continue;
      }
      if (sscanf(line, "i %u %15s %u", &a, t, &c) == 3 && nattr < 32) {
         const VkFormat base = t[0] == 'f' ? VK_FORMAT_R32G32B32A32_SFLOAT : t[0] == 'u' ? VK_FORMAT_R32G32B32A32_UINT : VK_FORMAT_R32G32B32A32_SINT;
         attr[nattr] = (VkVertexInputAttributeDescription){.location = a, .binding = 0, .format = base, .offset = 16 * nattr};
         nattr++;
      }
   }
   fclose(f);
   VkDescriptorSetLayout sets[MAX_SETS];
   for (uint32_t i = 0; i < nsets; i++) {
      VkDescriptorSetLayoutCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = nbind[i], .pBindings = bind[i]};
      CHECK(vkCreateDescriptorSetLayout(device, &ci, NULL, &sets[i]));
   }
   VkPushConstantRange pcr = {VK_SHADER_STAGE_VERTEX_BIT, 0, push};
   VkPipelineLayoutCreateInfo lci = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = nsets, .pSetLayouts = sets,
      .pushConstantRangeCount = push ? 1 : 0, .pPushConstantRanges = &pcr};
   VkPipelineLayout layout;
   CHECK(vkCreatePipelineLayout(device, &lci, NULL, &layout));

   VkPipelineShaderStageCreateInfo stages[2];
   for (int i = 0; i < 2; i++) {
      size_t size;
      void *code = read_file(argv[2 + i], &size);
      VkShaderModuleCreateInfo mi = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = size, .pCode = code};
      stages[i] = (VkPipelineShaderStageCreateInfo){.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
         .stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT, .pName = i ? "main" : entry};
      CHECK(vkCreateShaderModule(device, &mi, NULL, &stages[i].module));
   }
   VkVertexInputBindingDescription vb = {0, 16 * (nattr ? nattr : 1), VK_VERTEX_INPUT_RATE_VERTEX};
   VkPipelineVertexInputStateCreateInfo vis = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
      .vertexBindingDescriptionCount = nattr ? 1 : 0, .pVertexBindingDescriptions = &vb,
      .vertexAttributeDescriptionCount = nattr, .pVertexAttributeDescriptions = attr};
   VkPipelineInputAssemblyStateCreateInfo ias = {.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
   VkViewport vp = {0, 0, 64, 64, 0, 1};
   VkRect2D sc = {{0, 0}, {64, 64}};
   VkPipelineViewportStateCreateInfo vps = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sc};
   VkPipelineRasterizationStateCreateInfo rs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1};
   VkPipelineMultisampleStateCreateInfo ms = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
   VkPipelineColorBlendAttachmentState ba = {.colorWriteMask = 15};
   VkPipelineColorBlendStateCreateInfo cb = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &ba};
   VkFormat format = VK_FORMAT_R16G16B16A16_SFLOAT;
   VkPipelineRenderingCreateInfo ri = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
      .viewMask = getenv("VSC_VIEW_MASK") ? strtoul(getenv("VSC_VIEW_MASK"), NULL, 0) : 0, .colorAttachmentCount = 1, .pColorAttachmentFormats = &format};
   VkGraphicsPipelineCreateInfo gpi = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .pNext = &ri, .stageCount = 2, .pStages = stages,
      .pVertexInputState = &vis, .pInputAssemblyState = &ias, .pViewportState = &vps, .pRasterizationState = &rs, .pMultisampleState = &ms,
      .pColorBlendState = &cb, .layout = layout};
   VkPipelineCacheCreateInfo pci = {.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
   VkPipelineCache cache;
   CHECK(vkCreatePipelineCache(device, &pci, NULL, &cache));
   VkPipeline pipeline;
   CHECK(vkCreateGraphicsPipelines(device, cache, 1, &gpi, NULL, &pipeline));
   size_t size = 0;
   CHECK(vkGetPipelineCacheData(device, cache, &size, NULL));
   void *data = malloc(size);
   CHECK(vkGetPipelineCacheData(device, cache, &size, data));
   f = fopen(argv[5], "wb");
   if (!f || fwrite(data, 1, size, f) != size) return 1;
   fclose(f);
   printf("ok sets=%u push=%u attrs=%u cache=%zu\n", nsets, push, nattr, size);
   fflush(stdout);
   _exit(0); /* skip the driver's exit handlers */
}
