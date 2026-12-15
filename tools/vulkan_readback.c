/* CPU read speed of memory the GPU just wrote, per host-visible memory type: the way TOTKDroid
 * merges GPU results into guest memory after waiting for a submission (compare 8-byte words of
 * the mapped buffer against a snapshot, write only what differs).
 *
 * usage: vulkan_readback driver.so [MiB [reps]]
 * For every host-visible type: vkCmdFillBuffer writes the buffer, the queue idles, a
 * non-coherent type is invalidated (timed separately), then the compare loop runs over the
 * mapping. Prints the memory types and READBACK lines with the median over reps.
 */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(call) do { VkResult r = (call); if (r != VK_SUCCESS) { \
   fprintf(stderr, "%s failed: %d\n", #call, r); return 1; } } while (0)
#define LOAD(name) PFN_##name name = (PFN_##name)get(instance, #name); \
   if (!name) { fprintf(stderr, "%s missing\n", #name); return 1; }

static double
now_us(void)
{
   struct timespec ts;
   clock_gettime(CLOCK_MONOTONIC, &ts);
   return ts.tv_sec * 1e6 + ts.tv_nsec / 1e3;
}

static int
compare_double(const void *a, const void *b)
{
   double x = *(const double *)a, y = *(const double *)b;
   return (x > y) - (x < y);
}

/* The game's loop: equal words are skipped, a differing word is written to dst. */
static __attribute__((noinline)) uint64_t
merge(const volatile uint64_t *src, const uint64_t *base, uint64_t *dst, size_t n)
{
   uint64_t diffs = 0;
   for (size_t i = 0; i < n; i++) {
      const uint64_t s = src[i];
      if (s != base[i]) {
         dst[i] = s;
         diffs++;
      }
   }
   return diffs;
}

int
main(int argc, char **argv)
{
   setbuf(stdout, NULL);
   if (argc < 2) {
      fprintf(stderr, "usage: %s driver [MiB [reps]]\n", argv[0]);
      return 2;
   }
   const size_t size = (argc > 2 ? strtoul(argv[2], NULL, 10) : 8) << 20;
   const unsigned reps = argc > 3 ? strtoul(argv[3], NULL, 10) : 9;
   if (!size || !reps || reps > 64)
      return 2;

   void *library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
   if (!library) { fprintf(stderr, "%s\n", dlerror()); return 1; }
   PFN_vkGetInstanceProcAddr get = dlsym(library, "vk_icdGetInstanceProcAddr");
   if (!get) get = dlsym(library, "vkGetInstanceProcAddr");
   PFN_vkCreateInstance create = NULL;
   if (!get) {
      hwvulkan_module_t *module = dlsym(library, HAL_MODULE_INFO_SYM_AS_STR);
      hwvulkan_device_t *hal = NULL;
      if (!module || module->common.methods->open(&module->common, HWVULKAN_DEVICE_0,
                                                 (hw_device_t **)&hal))
         return 1;
      get = hal->GetInstanceProcAddr;
      create = hal->CreateInstance;
   }
   if (!create) create = (PFN_vkCreateInstance)get(NULL, "vkCreateInstance");
   VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
      .pApplicationName = "g2_readback", .apiVersion = VK_API_VERSION_1_1};
   VkInstanceCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
      .pApplicationInfo = &app};
   VkInstance instance;
   CHECK(create(&ici, NULL, &instance));
   LOAD(vkEnumeratePhysicalDevices); LOAD(vkGetPhysicalDeviceMemoryProperties);
   LOAD(vkGetPhysicalDeviceQueueFamilyProperties); LOAD(vkCreateDevice); LOAD(vkGetDeviceQueue);
   LOAD(vkCreateBuffer); LOAD(vkGetBufferMemoryRequirements); LOAD(vkAllocateMemory);
   LOAD(vkBindBufferMemory); LOAD(vkMapMemory); LOAD(vkUnmapMemory); LOAD(vkFreeMemory);
   LOAD(vkDestroyBuffer); LOAD(vkInvalidateMappedMemoryRanges); LOAD(vkCreateCommandPool);
   LOAD(vkAllocateCommandBuffers); LOAD(vkBeginCommandBuffer); LOAD(vkEndCommandBuffer);
   LOAD(vkResetCommandBuffer); LOAD(vkCmdFillBuffer); LOAD(vkCmdPipelineBarrier);
   LOAD(vkQueueSubmit); LOAD(vkQueueWaitIdle); LOAD(vkDestroyCommandPool);
   LOAD(vkDestroyDevice); LOAD(vkDestroyInstance);

   uint32_t count = 1;
   VkPhysicalDevice physical;
   CHECK(vkEnumeratePhysicalDevices(instance, &count, &physical));
   if (!count) return 1;
   uint32_t family_count = 0;
   vkGetPhysicalDeviceQueueFamilyProperties(physical, &family_count, NULL);
   VkQueueFamilyProperties families[16];
   if (family_count > 16) family_count = 16;
   vkGetPhysicalDeviceQueueFamilyProperties(physical, &family_count, families);
   uint32_t family = 0;
   while (family < family_count && !(families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT))
      family++;
   if (family == family_count) return 1;
   float priority = 1;
   VkDeviceQueueCreateInfo qci = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
      .queueFamilyIndex = family, .queueCount = 1, .pQueuePriorities = &priority};
   VkDeviceCreateInfo dci = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
      .queueCreateInfoCount = 1, .pQueueCreateInfos = &qci};
   VkDevice device;
   CHECK(vkCreateDevice(physical, &dci, NULL, &device));
   VkQueue queue;
   vkGetDeviceQueue(device, family, 0, &queue);
   VkPhysicalDeviceMemoryProperties mp;
   vkGetPhysicalDeviceMemoryProperties(physical, &mp);
   for (uint32_t i = 0; i < mp.memoryTypeCount; i++) {
      const VkMemoryPropertyFlags f = mp.memoryTypes[i].propertyFlags;
      printf("TYPE %u heap %u flags 0x%x%s%s%s%s\n", i, mp.memoryTypes[i].heapIndex, f,
             (f & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) ? " DL" : "",
             (f & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) ? " HV" : "",
             (f & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) ? " HC" : "",
             (f & VK_MEMORY_PROPERTY_HOST_CACHED_BIT) ? " CACHED" : "");
   }

   VkCommandPoolCreateInfo pci = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, .queueFamilyIndex = family};
   VkCommandPool pool;
   CHECK(vkCreateCommandPool(device, &pci, NULL, &pool));
   VkCommandBufferAllocateInfo cai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool = pool, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1};
   VkCommandBuffer cmd;
   CHECK(vkAllocateCommandBuffers(device, &cai, &cmd));

   const size_t n = size / 8;
   uint64_t *base = malloc(size), *dst = malloc(size);
   if (!base || !dst) return 1;

   for (uint32_t t = 0; t < mp.memoryTypeCount; t++) {
      const VkMemoryPropertyFlags f = mp.memoryTypes[t].propertyFlags;
      if (!(f & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT))
         continue;
      VkBufferCreateInfo bci = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size,
         .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT};
      VkBuffer buffer;
      CHECK(vkCreateBuffer(device, &bci, NULL, &buffer));
      VkMemoryRequirements req;
      vkGetBufferMemoryRequirements(device, buffer, &req);
      if (!(req.memoryTypeBits & (1u << t))) {
         printf("READBACK type %u not allowed for buffers\n", t);
         continue;
      }
      VkMemoryAllocateInfo mai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
         .allocationSize = req.size, .memoryTypeIndex = t};
      VkDeviceMemory memory;
      CHECK(vkAllocateMemory(device, &mai, NULL, &memory));
      CHECK(vkBindBufferMemory(device, buffer, memory, 0));
      void *map;
      CHECK(vkMapMemory(device, memory, 0, VK_WHOLE_SIZE, 0, &map));

      double inval[64], loop[64];
      uint64_t diffs = 0;
      for (unsigned r = 0; r < reps; r++) {
         const uint32_t pattern = 0x01010101u * (r + 1);
         for (size_t i = 0; i < n; i++)
            base[i] = (r & 1) ? 0x0101010101010101ull * (r + 1) : 0;
         VkCommandBufferBeginInfo bi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
            .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
         CHECK(vkResetCommandBuffer(cmd, 0));
         CHECK(vkBeginCommandBuffer(cmd, &bi));
         vkCmdFillBuffer(cmd, buffer, 0, VK_WHOLE_SIZE, pattern);
         VkMemoryBarrier mb = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
            .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
            .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
         vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                              0, 1, &mb, 0, NULL, 0, NULL);
         CHECK(vkEndCommandBuffer(cmd));
         VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1,
            .pCommandBuffers = &cmd};
         CHECK(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
         CHECK(vkQueueWaitIdle(queue));
         double t0 = now_us();
         if (!(f & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) {
            VkMappedMemoryRange range = {.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,
               .memory = memory, .offset = 0, .size = VK_WHOLE_SIZE};
            CHECK(vkInvalidateMappedMemoryRanges(device, 1, &range));
         }
         double t1 = now_us();
         diffs = merge(map, base, dst, n);
         double t2 = now_us();
         inval[r] = t1 - t0;
         loop[r] = t2 - t1;
      }
      qsort(inval, reps, sizeof(double), compare_double);
      qsort(loop, reps, sizeof(double), compare_double);
      printf("READBACK type %u flags 0x%x MiB %zu invalidate_us %.0f merge_us %.0f "
             "merge_MBps %.0f diffs_last %llu\n",
             t, f, size >> 20, inval[reps / 2], loop[reps / 2],
             size / loop[reps / 2], (unsigned long long)diffs);
      vkUnmapMemory(device, memory);
      vkDestroyBuffer(device, buffer, NULL);
      vkFreeMemory(device, memory, NULL);
   }
   vkDestroyCommandPool(device, pool, NULL);
   vkDestroyDevice(device, NULL);
   vkDestroyInstance(instance, NULL);
   return 0;
}
