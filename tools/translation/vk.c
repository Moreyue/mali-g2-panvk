/* Native Vulkan half of the paired translation benchmark. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "bench.h"
#include <vulkan/vulkan.h>
#include <stdbool.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "work_spv.h"
#include "tile_spv.h"

static unsigned
vkbench_memory_type(const VkPhysicalDeviceMemoryProperties *memory,
                    unsigned bits, VkMemoryPropertyFlags required,
                    VkMemoryPropertyFlags preferred)
{
   unsigned fallback = UINT32_MAX;
   for (unsigned i = 0; i < memory->memoryTypeCount; ++i) {
      VkMemoryPropertyFlags flags = memory->memoryTypes[i].propertyFlags;
      if (!(bits & (1u << i)) || (flags & required) != required)
         continue;
      if ((flags & preferred) == preferred)
         return i;
      if (fallback == UINT32_MAX)
         fallback = i;
   }
   return fallback;
}

int
run_bench(const struct config *c)
{
   VkInstance instance = VK_NULL_HANDLE;
   VkDevice device = VK_NULL_HANDLE;
   VkBuffer buffer = VK_NULL_HANDLE, readback = VK_NULL_HANDLE;
   VkDeviceMemory memory = VK_NULL_HANDLE, readback_memory = VK_NULL_HANDLE;
   VkDescriptorSetLayout descriptor_layout = VK_NULL_HANDLE;
   VkDescriptorPool descriptor_pool = VK_NULL_HANDLE;
   VkPipelineLayout layout = VK_NULL_HANDLE;
   VkShaderModule shader = VK_NULL_HANDLE;
   VkPipeline pipeline = VK_NULL_HANDLE;
   VkCommandPool command_pool = VK_NULL_HANDLE;
   const unsigned depth = c->inflight ? c->inflight : 1;
   VkFence fences[MAX_INFLIGHT] = {0};
   VkQueryPool queries = VK_NULL_HANDLE;
   VkPhysicalDevice *devices = NULL;
   VkQueueFamilyProperties *families = NULL;
   void *mapped = NULL;
   int result = 1;

#define VKBENCH_CHECK(call) do { \
   VkResult status_ = (call); \
   if (status_ != VK_SUCCESS) { \
      fprintf(stderr, "%s failed with %d at line %d\n", \
              #call, (int)status_, __LINE__); \
      goto done; \
   } \
} while (0)

   const uint64_t words = (uint64_t)c->groups * 64 *
                         (c->independent ? c->dispatches : 1);
   const uint64_t frames = (uint64_t)c->warmup + c->samples;
   if (!c->groups || !c->dispatches || !c->samples ||
       words > UINT32_MAX || frames > UINT32_MAX) {
      fprintf(stderr, "Invalid Vulkan benchmark dimensions\n");
      goto done;
   }
   const VkDeviceSize bytes = words * sizeof(uint32_t);
   VkApplicationInfo application = {
      .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
      .pApplicationName = "translation-bench-vulkan",
      .apiVersion = VK_API_VERSION_1_3,
   };
   VkInstanceCreateInfo instance_info = {
      .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
      .pApplicationInfo = &application,
   };
   VKBENCH_CHECK(vkCreateInstance(&instance_info, NULL, &instance));

   uint32_t device_count = 0;
   VKBENCH_CHECK(vkEnumeratePhysicalDevices(instance, &device_count, NULL));
   if (!device_count) {
      fprintf(stderr, "No Vulkan physical device\n");
      goto done;
   }
   devices = calloc(device_count, sizeof(*devices));
   if (!devices)
      goto done;
   VKBENCH_CHECK(vkEnumeratePhysicalDevices(instance, &device_count, devices));
   VkPhysicalDevice physical = VK_NULL_HANDLE;
   uint32_t family = UINT32_MAX;
   unsigned timestamp_bits = 0;
   for (uint32_t i = 0; i < device_count && !physical; ++i) {
      uint32_t count = 0;
      vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &count, NULL);
      free(families);
      families = calloc(count, sizeof(*families));
      if (!families)
         goto done;
      vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &count, families);
      for (uint32_t j = 0; j < count; ++j) {
         const VkQueueFlags required = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
         if (families[j].queueCount &&
             (families[j].queueFlags & required) == required) {
            physical = devices[i];
            family = j;
            timestamp_bits = families[j].timestampValidBits;
            break;
         }
      }
   }
   if (!physical) {
      fprintf(stderr, "No Vulkan graphics and compute queue\n");
      goto done;
   }
   VkPhysicalDeviceProperties properties;
   VkPhysicalDeviceMemoryProperties memory_properties;
   VkPhysicalDeviceIDProperties id = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
   VkPhysicalDeviceProperties2 props = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,
                                        .pNext = &id};
   vkGetPhysicalDeviceProperties2(physical, &props);
   properties = props.properties;
#ifdef _WIN32
   if (!id.deviceLUIDValid) {
      fprintf(stderr, "No comparable adapter LUID\n");
      goto done;
   }
   adapter(id.deviceLUID, VK_LUID_SIZE);
#else
   adapter(id.deviceUUID, VK_UUID_SIZE);
#endif
   vkGetPhysicalDeviceMemoryProperties(physical, &memory_properties);
   if (bytes > properties.limits.maxStorageBufferRange ||
       c->groups > properties.limits.maxComputeWorkGroupCount[0] ||
       properties.limits.maxComputeWorkGroupSize[0] < 64 ||
       properties.limits.maxComputeWorkGroupInvocations < 64) {
      fprintf(stderr, "Vulkan benchmark exceeds device limits\n");
      goto done;
   }
   fprintf(stderr, "Vulkan device=%s vendor=%04x device=%04x driver=%u "
           "queue=%u timestamp_bits=%u period_ns=%g buffer_bytes=%" PRIu64 "\n",
           properties.deviceName, properties.vendorID, properties.deviceID,
           properties.driverVersion, family, timestamp_bits,
           (double)properties.limits.timestampPeriod, (uint64_t)bytes);

   float priority = 1.0f;
   VkDeviceQueueCreateInfo queue_info = {
      .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
      .queueFamilyIndex = family,
      .queueCount = 1,
      .pQueuePriorities = &priority,
   };
   VkPhysicalDeviceSynchronization2Features sync2 = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES,
      .synchronization2 = VK_TRUE,
   };
   VkDeviceCreateInfo device_info = {
      .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
      .pNext = &sync2,
      .queueCreateInfoCount = 1,
      .pQueueCreateInfos = &queue_info,
   };
   VKBENCH_CHECK(vkCreateDevice(physical, &device_info, NULL, &device));
   VkQueue queue;
   vkGetDeviceQueue(device, family, 0, &queue);

   VkBufferCreateInfo buffer_info = {
      .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
      .size = bytes,
      .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
               VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
      .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
   };
   VKBENCH_CHECK(vkCreateBuffer(device, &buffer_info, NULL, &buffer));
   VkMemoryRequirements requirements;
   vkGetBufferMemoryRequirements(device, buffer, &requirements);
   unsigned memory_type = vkbench_memory_type(&memory_properties,
      requirements.memoryTypeBits, 0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
   if (memory_type == UINT32_MAX) {
      fprintf(stderr, "No memory type for Vulkan storage buffer\n");
      goto done;
   }
   VkMemoryAllocateInfo allocation = {
      .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
      .allocationSize = requirements.size,
      .memoryTypeIndex = memory_type,
   };
   VKBENCH_CHECK(vkAllocateMemory(device, &allocation, NULL, &memory));
   VKBENCH_CHECK(vkBindBufferMemory(device, buffer, memory, 0));
   buffer_info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
   VKBENCH_CHECK(vkCreateBuffer(device, &buffer_info, NULL, &readback));
   vkGetBufferMemoryRequirements(device, readback, &requirements);
   memory_type = vkbench_memory_type(&memory_properties, requirements.memoryTypeBits,
      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT, VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
   if (memory_type == UINT32_MAX) {
      fprintf(stderr, "No host-visible memory type for Vulkan readback\n");
      goto done;
   }
   const bool coherent = (memory_properties.memoryTypes[memory_type].propertyFlags &
                          VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0;
   allocation.allocationSize = requirements.size;
   allocation.memoryTypeIndex = memory_type;
   VKBENCH_CHECK(vkAllocateMemory(device, &allocation, NULL, &readback_memory));
   VKBENCH_CHECK(vkBindBufferMemory(device, readback, readback_memory, 0));

   VkDescriptorSetLayoutBinding binding = {
      .binding = 0,
      .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
      .descriptorCount = 1,
      .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT,
   };
   VkDescriptorSetLayoutCreateInfo descriptor_info = {
      .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
      .bindingCount = 1,
      .pBindings = &binding,
   };
   VKBENCH_CHECK(vkCreateDescriptorSetLayout(device, &descriptor_info, NULL,
                                            &descriptor_layout));
   VkPushConstantRange constants = {
      .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT,
      .offset = 0,
      .size = 2 * sizeof(uint32_t),
   };
   VkPipelineLayoutCreateInfo layout_info = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
      .setLayoutCount = 1,
      .pSetLayouts = &descriptor_layout,
      .pushConstantRangeCount = 1,
      .pPushConstantRanges = &constants,
   };
   VKBENCH_CHECK(vkCreatePipelineLayout(device, &layout_info, NULL, &layout));
   VkShaderModuleCreateInfo shader_info = {
      .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
      .codeSize = c->shared ? sizeof(tile_spv) : sizeof(work_spv),
      .pCode = c->shared ? tile_spv : work_spv,
   };
   VKBENCH_CHECK(vkCreateShaderModule(device, &shader_info, NULL, &shader));
   VkComputePipelineCreateInfo pipeline_info = {
      .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
      .stage = {
         .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
         .stage = VK_SHADER_STAGE_COMPUTE_BIT,
         .module = shader,
         .pName = "main",
      },
      .layout = layout,
   };
   VKBENCH_CHECK(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pipeline_info,
                                         NULL, &pipeline));
   VkDescriptorPoolSize pool_size = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1};
   VkDescriptorPoolCreateInfo descriptor_pool_info = {
      .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
      .maxSets = 1,
      .poolSizeCount = 1,
      .pPoolSizes = &pool_size,
   };
   VKBENCH_CHECK(vkCreateDescriptorPool(device, &descriptor_pool_info, NULL,
                                       &descriptor_pool));
   VkDescriptorSetAllocateInfo descriptor_allocation = {
      .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
      .descriptorPool = descriptor_pool,
      .descriptorSetCount = 1,
      .pSetLayouts = &descriptor_layout,
   };
   VkDescriptorSet descriptor;
   VKBENCH_CHECK(vkAllocateDescriptorSets(device, &descriptor_allocation, &descriptor));
   VkDescriptorBufferInfo data = {buffer, 0, bytes};
   VkWriteDescriptorSet write = {
      .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
      .dstSet = descriptor,
      .dstBinding = 0,
      .descriptorCount = 1,
      .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
      .pBufferInfo = &data,
   };
   vkUpdateDescriptorSets(device, 1, &write, 0, NULL);

   VkCommandPoolCreateInfo pool_info = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
      .queueFamilyIndex = family,
   };
   VKBENCH_CHECK(vkCreateCommandPool(device, &pool_info, NULL, &command_pool));
   VkCommandBufferAllocateInfo command_allocation = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool = command_pool,
      .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
      .commandBufferCount = depth,
   };
   VkCommandBuffer commands[MAX_INFLIGHT];
   VKBENCH_CHECK(vkAllocateCommandBuffers(device, &command_allocation, commands));
   VkCommandBuffer command = commands[0];
   VkFenceCreateInfo fence_info = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
   for (unsigned i = 0; i < depth; i++)
      VKBENCH_CHECK(vkCreateFence(device, &fence_info, NULL, &fences[i]));
   VkFence fence = fences[0];
   if (timestamp_bits && !c->inflight) {
      VkQueryPoolCreateInfo query_info = {
         .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
         .queryType = VK_QUERY_TYPE_TIMESTAMP,
         .queryCount = 2,
      };
      VKBENCH_CHECK(vkCreateQueryPool(device, &query_info, NULL, &queries));
   }

   VkCommandBufferBeginInfo begin_info = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
   };
   VkBufferMemoryBarrier barrier = {
      .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER,
      .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
      .dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
      .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .buffer = buffer,
      .offset = 0,
      .size = bytes,
   };
   VkSubmitInfo submit = {
      .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
      .commandBufferCount = 1,
      .pCommandBuffers = &command,
   };
   if (!c->record_only) {
      VKBENCH_CHECK(vkBeginCommandBuffer(command, &begin_info));
      vkCmdFillBuffer(command, buffer, 0, bytes, 0);
      vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT,
         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, NULL, 1, &barrier, 0, NULL);
      VKBENCH_CHECK(vkEndCommandBuffer(command));
      VKBENCH_CHECK(vkQueueSubmit(queue, 1, &submit, fence));
      VKBENCH_CHECK(vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX));
   }

   barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
   /* Match vkd3d-proton 3.2's legacy buffer UAV barrier on a graphics +
    * compute queue without ray tracing. Both controls use synchronization2.
    */
   const VkPipelineStageFlags2 stages = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
      VK_PIPELINE_STAGE_2_PRE_RASTERIZATION_SHADERS_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
   const VkAccessFlags2 access = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
   VkMemoryBarrier2 global = {
      .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
      .srcStageMask = stages, .dstStageMask = stages,
      .srcAccessMask = access, .dstAccessMask = access,
   };
   VkBufferMemoryBarrier2 local = {
      .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2,
      .srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
      .dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
      .srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT, .dstAccessMask = access,
      .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .buffer = buffer, .size = bytes,
   };
   VkDependencyInfo dep = {
      .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
      .memoryBarrierCount = c->wide, .pMemoryBarriers = &global,
      .bufferMemoryBarrierCount = !c->wide, .pBufferMemoryBarriers = &local,
   };
   for (unsigned frame = 0; frame < frames; ++frame) {
      const struct batch_window window = batch_window(c, frame);
      command = commands[window.slot];
      fence = fences[window.slot];
      const uint64_t record_start = now_ns();
      VKBENCH_CHECK(vkResetCommandBuffer(command, 0));
      VKBENCH_CHECK(vkBeginCommandBuffer(command, &begin_info));
      if (queries) {
         vkCmdResetQueryPool(command, queries, 0, 2);
         vkCmdWriteTimestamp(command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, queries, 0);
      }
      vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
      vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_COMPUTE, layout,
                              0, 1, &descriptor, 0, NULL);
      for (unsigned d = 0; d < c->dispatches; ++d) {
         uint32_t params[2] = {c->independent ? d * c->groups * 64 : 0, d};
         vkCmdPushConstants(command, layout, VK_SHADER_STAGE_COMPUTE_BIT,
                             0, sizeof(params), params);
         vkCmdDispatch(command, c->groups, 1, 1);
         if (!c->independent || d + 1 == c->dispatches)
            vkCmdPipelineBarrier2(command, &dep);
      }
      if (queries) {
         vkCmdWriteTimestamp(command, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, queries, 1);
         /* Match D3D12 ResolveQueryData inside the submitted command buffer. */
         vkCmdCopyQueryPoolResults(command, queries, 0, 2, readback, 0, sizeof(uint64_t),
                                   VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
      }
      VKBENCH_CHECK(vkEndCommandBuffer(command));
      if (c->record_only)
         continue;
      const uint64_t record_end = now_ns();
      VKBENCH_CHECK(vkResetFences(device, 1, &fence));
      VKBENCH_CHECK(vkQueueSubmit(queue, 1, &submit, fence));
      const uint64_t submit_end = now_ns();
      if (window.wait_count)
         VKBENCH_CHECK(vkWaitForFences(device, window.wait_count, &fences[window.wait_first],
                                        VK_TRUE, UINT64_MAX));
      const uint64_t wait_end = window.wait_count ? now_ns() : submit_end;
      uint64_t gpu_ns = 0;
      if (queries) {
         VKBENCH_CHECK(vkMapMemory(device, readback_memory, 0, VK_WHOLE_SIZE, 0, &mapped));
         if (!coherent) {
            VkMappedMemoryRange range = {.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,
               .memory = readback_memory, .size = VK_WHOLE_SIZE};
            VKBENCH_CHECK(vkInvalidateMappedMemoryRanges(device, 1, &range));
         }
         const uint64_t *ticks = mapped;
         const uint64_t mask = timestamp_bits == 64 ? UINT64_MAX :
                               (UINT64_C(1) << timestamp_bits) - 1;
         gpu_ns = (uint64_t)((double)((ticks[1] - ticks[0]) & mask) *
                            properties.limits.timestampPeriod + 0.5);
         vkUnmapMemory(device, readback_memory);
         mapped = NULL;
      }
      sample(c, frame, record_start, record_end, submit_end, wait_end, gpu_ns);
   }

   if (c->record_only) {
      result = 0;
      goto done;
   }
   VKBENCH_CHECK(vkResetCommandBuffer(command, 0));
   VKBENCH_CHECK(vkBeginCommandBuffer(command, &begin_info));
   barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
   vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
      VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 1, &barrier, 0, NULL);
   VkBufferCopy copy = {0, 0, bytes};
   vkCmdCopyBuffer(command, buffer, readback, 1, &copy);
   VkBufferMemoryBarrier host_barrier = {
      .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER,
      .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
      .dstAccessMask = VK_ACCESS_HOST_READ_BIT,
      .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .buffer = readback,
      .offset = 0,
      .size = bytes,
   };
   vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT,
      VK_PIPELINE_STAGE_HOST_BIT, 0, 0, NULL, 1, &host_barrier, 0, NULL);
   VKBENCH_CHECK(vkEndCommandBuffer(command));
   VKBENCH_CHECK(vkResetFences(device, 1, &fence));
   VKBENCH_CHECK(vkQueueSubmit(queue, 1, &submit, fence));
   VKBENCH_CHECK(vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX));
   VKBENCH_CHECK(vkMapMemory(device, readback_memory, 0, VK_WHOLE_SIZE, 0, &mapped));
   if (!coherent) {
      VkMappedMemoryRange range = {
         .sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,
         .memory = readback_memory,
         .offset = 0,
         .size = VK_WHOLE_SIZE,
      };
      VKBENCH_CHECK(vkInvalidateMappedMemoryRanges(device, 1, &range));
   }
   result = verify(c, mapped);

done:
   if (device) {
      vkDeviceWaitIdle(device);
      if (mapped)
         vkUnmapMemory(device, readback_memory);
      if (queries)
         vkDestroyQueryPool(device, queries, NULL);
      for (unsigned i = 0; i < depth; i++)
         if (fences[i])
            vkDestroyFence(device, fences[i], NULL);
      if (command_pool)
         vkDestroyCommandPool(device, command_pool, NULL);
      if (descriptor_pool)
         vkDestroyDescriptorPool(device, descriptor_pool, NULL);
      if (pipeline)
         vkDestroyPipeline(device, pipeline, NULL);
      if (shader)
         vkDestroyShaderModule(device, shader, NULL);
      if (layout)
         vkDestroyPipelineLayout(device, layout, NULL);
      if (descriptor_layout)
         vkDestroyDescriptorSetLayout(device, descriptor_layout, NULL);
      if (buffer)
         vkDestroyBuffer(device, buffer, NULL);
      if (readback)
         vkDestroyBuffer(device, readback, NULL);
      if (memory)
         vkFreeMemory(device, memory, NULL);
      if (readback_memory)
         vkFreeMemory(device, readback_memory, NULL);
      vkDestroyDevice(device, NULL);
   }
   if (instance)
      vkDestroyInstance(instance, NULL);
   free(devices);
   free(families);
   return result;
#undef VKBENCH_CHECK
}
