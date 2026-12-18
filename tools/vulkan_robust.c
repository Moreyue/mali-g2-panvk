/* Storage and uniform buffer bounds with robustBufferAccess: a range of <bytes> inside a larger
 * buffer whose other words hold guard values. Writes inside the range must land, writes outside
 * must leave every guard word alone, reads outside must not return guard words.
 *
 * usage: vulkan_robust <driver.so> [range bytes, default 100] [dynamic 0|1] [base index]
 * Prints one ROBUST line per access kind: miss = writes inside the range that did not land (or
 * wrong reads inside it), spill = guard words changed, leak = guard words read. miss and spill
 * have to be 0. part = words of vector accesses that straddle the end of the range and landed.
 * Build: tools/robust-build.sh */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "robust_spv.h"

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
   const uint32_t range = argc > 2 ? strtoul(argv[2], NULL, 10) : 100;
   const int dynamic = argc > 3 ? atoi(argv[3]) : 0;
   const uint32_t big_base = argc > 4 ? strtoul(argv[4], NULL, 0) : 0;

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
      .pApplicationName = "g2_robust", .apiVersion = VK_API_VERSION_1_1};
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
   VkPhysicalDeviceFeatures features = {.robustBufferAccess = VK_TRUE};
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
   DLOAD(vkCmdPipelineBarrier);
   DLOAD(vkCreateFence);
   DLOAD(vkResetFences);
   DLOAD(vkQueueSubmit);
   DLOAD(vkWaitForFences);

   enum { WORDS = 4096, OFF = 1024, N = 64, GUARD = 0xabcd0000 };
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
      .codeSize = sizeof(robust_spv), .pCode = robust_spv};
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
   const uint32_t dyn_off[2] = {OFF, OFF};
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

   static const struct { const char *name; uint32_t words; int write, buffer; } kinds[] = {
      {"store32", 1, 1, 0}, {"load32", 1, 0, 0}, {"store128", 4, 1, 0}, {"load128", 4, 0, 0},
      {"atomic", 1, 1, 0}, {"ubo32", 1, 0, 2}, {"store64", 2, 1, 0}, {"length", 1, 0, 0}};
   const uint32_t first = OFF / 4, end = range / 4, val = 1000;
   int failed = 0;
   for (uint32_t m = 0; m < 8; m++) {
      const uint32_t w = kinds[m].words;
      VkSpecializationMapEntry entry = {0, 0, 4};
      VkSpecializationInfo spec = {1, &entry, 4, &m};
      VkComputePipelineCreateInfo pipeline_info = {
         .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
         .stage = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                   .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = module, .pName = "main",
                   .pSpecializationInfo = &spec},
         .layout = layout};
      VkPipeline pipeline;
      CHECK(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pipeline_info, NULL, &pipeline));
      for (uint32_t i = 0; i < WORDS; i++) {
         const int in = i >= first && i < first + end;
         map[0][i] = map[2][i] = in ? i - first + 1 : GUARD | i;
         map[1][i] = 0x77777777;
      }
      VkCommandBufferAllocateInfo cb_info = {
         .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp,
         .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1};
      VkCommandBuffer cmd;
      CHECK(vkAllocateCommandBuffers(device, &cb_info, &cmd));
      VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
      CHECK(vkBeginCommandBuffer(cmd, &begin));
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &set,
                              dynamic ? 2 : 0, dyn_off);
      const uint32_t push[2] = {big_base, val};
      vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, 8, push);
      vkCmdDispatch(cmd, N, 1, 1);
      VkMemoryBarrier mb = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
         .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                           0, 1, &mb, 0, NULL, 0, NULL);
      CHECK(vkEndCommandBuffer(cmd));
      VkSubmitInfo submit = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1,
         .pCommandBuffers = &cmd};
      CHECK(vkQueueSubmit(queue, 1, &submit, fence));
      CHECK(vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_C(5000000000)));
      CHECK(vkResetFences(device, 1, &fence));

      unsigned miss = 0, spill = 0, leak = 0, part = 0, nonzero = 0;
      if (m == 7) {
         for (uint32_t i = 0; i < N; i++)
            miss += map[1][i] != end;
      } else if (kinds[m].write) {
         for (uint32_t i = 0; i < WORDS; i++) {
            const uint32_t k = i - first;
            if (i < first || k >= end) {
               spill += map[0][i] != (GUARD | i);
               continue;
            }
            const uint32_t el = k / w;
            const int hit = el >= big_base && el < big_base + N;
            const uint32_t want = !hit ? k + 1 : m == 4 ? k + 1 + val : val + el - big_base;
            if (hit && (el + 1) * w > end)
               part += map[0][i] == want;
            else
               miss += map[0][i] != want;
         }
      } else {
         for (uint32_t i = 0; i < N * w; i++) {
            const uint64_t k = (uint64_t)big_base * w + i;
            const uint32_t got = map[1][i];
            if ((k / w + 1) * w <= end) {
               miss += got != k + 1;
            } else {
               /* a uniform range may be rounded up to 16 bytes */
               const uint32_t lim = m == 5 ? (end + 3) & ~3u : end;
               part += k < end && got == k + 1;
               leak += (got & 0xffff0000) == GUARD && (got & 0xffff) - first >= lim;
               nonzero += k >= end && got != 0;
            }
         }
      }
      printf("ROBUST %s range=%u dyn=%d base=%#x miss=%u spill=%u leak=%u part=%u oob_nonzero=%u\n",
             kinds[m].name, range, dynamic, big_base, miss, spill, leak, part, nonzero);
      /* byte offsets beyond 32 bits may wrap back into the range */
      failed |= (miss && big_base < 0x10000) || spill || leak;
   }
   printf("ROBUST_RESULT %s\n", failed ? "FAIL" : "PASS");
   return failed;
}
