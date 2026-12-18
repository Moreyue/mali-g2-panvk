/* Cost of dynamic-offset buffer accesses in a compute shader: wall time of one dispatch per access
 * kind, uniform against storage buffer, dependent chain against independent reads. Run it with the GPU
 * clock pinned; the kind "alu" is the loop without a buffer access.
 *
 * usage: vulkan_bufbench <driver.so> [robustBufferAccess 0|1, default 1] [loops, default 256] [groups]
 * Prints the best of 9 runs per kind. BUFBENCH_DUMP=<dir>: only write each pipeline cache there. Build: tools/robust-build.sh */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "bufbench_spv.h"

#define CHECK(call) do { VkResult r = (call); if (r != VK_SUCCESS) { \
   fprintf(stderr, "%s failed: %d\n", #call, r); return 1; } } while (0)
#define LOAD(name) PFN_##name name = (PFN_##name)get(instance, #name); \
   if (!name) { fprintf(stderr, "%s missing\n", #name); return 1; }
#define DLOAD(name) PFN_##name name = (PFN_##name)get_dev(device, #name); \
   if (!name) { fprintf(stderr, "%s missing\n", #name); return 1; }

int
main(int argc, char **argv)
{
   setbuf(stdout, NULL);
   if (argc < 2)
      return 2;
   const int robust = argc > 2 ? atoi(argv[2]) : 1;
   const uint32_t loops = argc > 3 ? strtoul(argv[3], NULL, 0) : 256;
   const uint32_t groups = argc > 4 ? strtoul(argv[4], NULL, 0) : 4096;
   const uint32_t range = 4096;
   const int dynamic = 0;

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
      .pApplicationName = "g2_bufbench", .apiVersion = VK_API_VERSION_1_1};
   VkInstanceCreateInfo instance_info = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
      .pApplicationInfo = &application};
   VkInstance instance;
   CHECK(create(&instance_info, NULL, &instance));
   LOAD(vkEnumeratePhysicalDevices);
   LOAD(vkGetPhysicalDeviceMemoryProperties);
   LOAD(vkCreateDevice);
   LOAD(vkGetDeviceProcAddr);
   PFN_vkGetDeviceProcAddr get_dev = vkGetDeviceProcAddr;
   uint32_t n = 1;
   VkPhysicalDevice physical;
   CHECK(vkEnumeratePhysicalDevices(instance, &n, &physical));
   VkPhysicalDeviceMemoryProperties mem_props;
   vkGetPhysicalDeviceMemoryProperties(physical, &mem_props);
   float priority = 1.0f;
   VkDeviceQueueCreateInfo queue_info = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
      .queueFamilyIndex = 0, .queueCount = 1, .pQueuePriorities = &priority};
   VkPhysicalDeviceFeatures features = {.robustBufferAccess = robust};
   VkDeviceCreateInfo device_info = {.pEnabledFeatures = &features,
      .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
      .queueCreateInfoCount = 1, .pQueueCreateInfos = &queue_info};
   VkDevice device;
   CHECK(vkCreateDevice(physical, &device_info, NULL, &device));

   DLOAD(vkGetDeviceQueue);
   DLOAD(vkCreateBuffer);
   DLOAD(vkGetBufferMemoryRequirements);
   DLOAD(vkAllocateMemory);
   DLOAD(vkBindBufferMemory);
   DLOAD(vkMapMemory);
   DLOAD(vkCreateShaderModule);
   DLOAD(vkCreateDescriptorSetLayout);
   DLOAD(vkCreatePipelineLayout);
   DLOAD(vkCreateComputePipelines);
   DLOAD(vkCreatePipelineCache);
   DLOAD(vkGetPipelineCacheData);
   DLOAD(vkCreateDescriptorPool);
   DLOAD(vkAllocateDescriptorSets);
   DLOAD(vkUpdateDescriptorSets);
   DLOAD(vkCreateCommandPool);
   DLOAD(vkAllocateCommandBuffers);
   DLOAD(vkBeginCommandBuffer);
   DLOAD(vkEndCommandBuffer);
   DLOAD(vkCmdBindPipeline);
   DLOAD(vkCmdBindDescriptorSets);
   DLOAD(vkCmdDispatch);
   DLOAD(vkCmdPushConstants);
   DLOAD(vkCreateFence);
   DLOAD(vkResetFences);
   DLOAD(vkQueueSubmit);
   DLOAD(vkWaitForFences);

   enum { WORDS = 4096, OFF = 1024 };
   VkBufferCreateInfo buffer_info = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
      .size = WORDS * 4,
      .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT};
   VkBuffer buf[3];
   uint32_t *map[3];
   for (int i = 0; i < 3; i++) {
      CHECK(vkCreateBuffer(device, &buffer_info, NULL, &buf[i]));
      VkMemoryRequirements req;
      vkGetBufferMemoryRequirements(device, buf[i], &req);
      uint32_t type = 0;
      const VkMemoryPropertyFlags want =
         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
      while (type < mem_props.memoryTypeCount &&
             (!(req.memoryTypeBits & (1u << type)) ||
              (mem_props.memoryTypes[type].propertyFlags & want) != want))
         type++;
      VkMemoryAllocateInfo alloc = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
         .allocationSize = req.size, .memoryTypeIndex = type};
      VkDeviceMemory memory;
      CHECK(vkAllocateMemory(device, &alloc, NULL, &memory));
      CHECK(vkBindBufferMemory(device, buf[i], memory, 0));
      CHECK(vkMapMemory(device, memory, 0, VK_WHOLE_SIZE, 0, (void **)&map[i]));
   }

   VkShaderModuleCreateInfo module_info = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
      .codeSize = sizeof(bufbench_spv), .pCode = bufbench_spv};
   VkShaderModule module;
   CHECK(vkCreateShaderModule(device, &module_info, NULL, &module));
   const VkDescriptorType ssbo = dynamic ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC
                                         : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
   const VkDescriptorType ubo = dynamic ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC
                                        : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
   const VkDescriptorType types[3] = {ssbo, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, ubo};
   VkDescriptorSetLayoutBinding bindings[3];
   VkDescriptorPoolSize sizes[3];
   for (int i = 0; i < 3; i++) {
      bindings[i] = (VkDescriptorSetLayoutBinding){.binding = i, .descriptorType = types[i],
         .descriptorCount = 1, .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT};
      sizes[i] = (VkDescriptorPoolSize){types[i], 1};
   }
   VkDescriptorSetLayoutCreateInfo set_info = {
      .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
      .bindingCount = 3, .pBindings = bindings};
   VkDescriptorSetLayout set_layout;
   CHECK(vkCreateDescriptorSetLayout(device, &set_info, NULL, &set_layout));
   VkPushConstantRange pcr = {VK_SHADER_STAGE_COMPUTE_BIT, 0, 8};
   VkPipelineLayoutCreateInfo layout_info = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
      .setLayoutCount = 1, .pSetLayouts = &set_layout,
      .pushConstantRangeCount = 1, .pPushConstantRanges = &pcr};
   VkPipelineLayout layout;
   CHECK(vkCreatePipelineLayout(device, &layout_info, NULL, &layout));
   VkDescriptorPoolCreateInfo pool_info = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
      .maxSets = 1, .poolSizeCount = 3, .pPoolSizes = sizes};
   VkDescriptorPool pool;
   CHECK(vkCreateDescriptorPool(device, &pool_info, NULL, &pool));
   VkDescriptorSetAllocateInfo ds_info = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
      .descriptorPool = pool, .descriptorSetCount = 1, .pSetLayouts = &set_layout};
   VkDescriptorSet set;
   CHECK(vkAllocateDescriptorSets(device, &ds_info, &set));
   VkDescriptorBufferInfo dbi[3] = {{buf[0], dynamic ? 0 : OFF, range}, {buf[1], 0, VK_WHOLE_SIZE},
                                    {buf[2], dynamic ? 0 : OFF, range}};
   VkWriteDescriptorSet writes[3];
   for (int i = 0; i < 3; i++)
      writes[i] = (VkWriteDescriptorSet){.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
         .dstSet = set, .dstBinding = i, .descriptorCount = 1, .descriptorType = types[i],
         .pBufferInfo = &dbi[i]};
   vkUpdateDescriptorSets(device, 3, writes, 0, NULL);

   VkCommandPoolCreateInfo cp_info = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .queueFamilyIndex = 0};
   VkCommandPool cp;
   CHECK(vkCreateCommandPool(device, &cp_info, NULL, &cp));
   VkQueue queue;
   vkGetDeviceQueue(device, 0, 0, &queue);
   VkFenceCreateInfo fence_info = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
   VkFence fence;
   CHECK(vkCreateFence(device, &fence_info, NULL, &fence));

   static const struct { const char *name; uint32_t per_loop; } kinds[] = {
      {"alu", 1}, {"ubo_chain", 1}, {"ubo_four", 4}, {"ssbo_chain", 1}, {"ssbo_four", 4},
      {"store", 1}, {"store_four", 4}, {"br_uni", 1}, {"br_div", 1},
      {"ladder_uni", 1}, {"ladder_div", 1}};
   for (int i = 0; i < 3; i++)
      memset(map[i], 0, WORDS * 4);
   double alu = 0;
   for (uint32_t m = 0; m < 11; m++) {
      VkSpecializationMapEntry entry = {0, 0, 4};
      VkSpecializationInfo spec = {1, &entry, 4, &m};
      VkComputePipelineCreateInfo pipeline_info = {
         .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
         .stage = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                   .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = module, .pName = "main",
                   .pSpecializationInfo = &spec},
         .layout = layout};
      VkPipeline pipeline;
      VkPipelineCache cache = VK_NULL_HANDLE;
      const char *dump = getenv("BUFBENCH_DUMP");
      if (dump) {
         VkPipelineCacheCreateInfo pc = {.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
         CHECK(vkCreatePipelineCache(device, &pc, NULL, &cache));
      }
      CHECK(vkCreateComputePipelines(device, cache, 1, &pipeline_info, NULL, &pipeline));
      if (dump) {
         char path[256];
         size_t size = 0;
         CHECK(vkGetPipelineCacheData(device, cache, &size, NULL));
         void *data = malloc(size);
         CHECK(vkGetPipelineCacheData(device, cache, &size, data));
         snprintf(path, sizeof(path), "%s/cache-%s.bin", dump, kinds[m].name);
         FILE *f = fopen(path, "wb");
         if (!f)
            return 1;
         fwrite(data, 1, size, f);
         fclose(f);
         free(data);
         continue;
      }
      VkCommandBufferAllocateInfo cb_info = {
         .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp,
         .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1};
      VkCommandBuffer cmd;
      CHECK(vkAllocateCommandBuffers(device, &cb_info, &cmd));
      VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
      CHECK(vkBeginCommandBuffer(cmd, &begin));
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &set, 0, NULL);
      const uint32_t push[2] = {loops, 255};
      vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, 8, push);
      vkCmdDispatch(cmd, groups, 1, 1);
      CHECK(vkEndCommandBuffer(cmd));
      double best = 1e9;
      for (int run = 0; run < 9; run++) {
         struct timespec t0, t1;
         VkSubmitInfo submit = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1,
            .pCommandBuffers = &cmd};
         clock_gettime(CLOCK_MONOTONIC, &t0);
         CHECK(vkQueueSubmit(queue, 1, &submit, fence));
         CHECK(vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_C(5000000000)));
         clock_gettime(CLOCK_MONOTONIC, &t1);
         CHECK(vkResetFences(device, 1, &fence));
         const double ms = (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6;
         if (ms < best)
            best = ms;
      }
      if (m == 0)
         alu = best;
      /* ns of the whole GPU per access of one warp (16 threads), above the empty loop */
      uint32_t hash = 0;
      for (int i = 0; i < 1024; i++)
         hash = (hash ^ map[1][i]) * 16777619u + (hash >> 13);
      printf("BUFBENCH %-10s robust=%d ms=%.3f hash=%08x over_alu_ns_per_warp_access=%.3f\n",
             kinds[m].name, robust, best, hash, (best - alu) * 1e6 / ((double)groups * 4 * loops * kinds[m].per_loop));
   }
   return 0;
}
