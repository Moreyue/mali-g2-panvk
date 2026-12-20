/* VK_EXT_external_memory_host: the CPU's own pages as a GPU buffer, the way TOTKDroid imports the guest heap
 * (LARECOMP_VK_HOST_IMPORT=1): anonymous memory, explicit cache maintenance by host address.
 *
 * usage: vulkan_hostimport driver.so [MiB [rounds]]
 * Each round: the CPU writes the first half and cleans it, the GPU copies it to the second half (in two pieces), the CPU
 * cleans and invalidates the second half and compares. Round 0 runs on pages touched before the import only by reads,
 * the last one after a second import of the same range (the app re-imports when the heap grows).
 * Then the free: the CPU writes 1 MiB of an import and the import is freed with the lines still dirty; the kernel ends its
 * DMA mapping with a cache invalidate. DIRTY counts what was lost (a failure). RACE does the same with a thread that keeps
 * writing during the free, which a driver cannot protect; it is only reported.
 * Then uniform buffers read in place, as TOTKDroid binds its character materials: 55 rows in imported memory, the CPU
 * writes the first 36 without cleaning them, a GPU copy in the same command buffer writes the rest, a shader copies what
 * it reads. UBO counts the rounds with a row of the CPU's older values (a failure: PANVK_G2_IMPORT_CLEAN cleans them) and
 * with a wrong row of the copy.
 * Run it under "strace -f -e trace=ioctl,mmap,munmap" to see what the driver asks of the kernel.
 */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include "work/ubostale.h"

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

static void
cache_clean(const void *at, size_t size)
{
   for (uintptr_t p = (uintptr_t)at & ~63ull; p < (uintptr_t)at + size; p += 64)
      __asm__ volatile("dc cvac, %0" :: "r"(p) : "memory");
   __asm__ volatile("dsb sy" ::: "memory");
}

static void
cache_clean_inv(const void *at, size_t size)
{
   for (uintptr_t p = (uintptr_t)at & ~63ull; p < (uintptr_t)at + size; p += 64)
      __asm__ volatile("dc civac, %0" :: "r"(p) : "memory");
   __asm__ volatile("dsb sy" ::: "memory");
}

#define DIRTY_SIZE (1u << 20)
static atomic_int race_stop;
static unsigned race_lost;

/* Every word it wrote must still be there on the next pass. */
static void *
race_thread(void *arg)
{
   volatile uint32_t *at = arg;
   for (uint32_t v = 1; !atomic_load_explicit(&race_stop, memory_order_relaxed); v++) {
      for (size_t i = 0; i < DIRTY_SIZE / 4; i += 16) {
         if (v > 1 && at[i] != v - 1) race_lost++;
         at[i] = v;
      }
   }
   return NULL;
}

#define UBO_ROWS 55
#define UBO_CPU_ROWS 36
#define UBO_SIZE (UBO_ROWS * 16)
#define UBO_STRIDE 1024 /* the app's two buffers alternate */

static int
ubo_test(PFN_vkGetInstanceProcAddr get, VkInstance instance, VkPhysicalDevice physical, VkDevice device, VkQueue queue,
         VkCommandBuffer cmd, PFN_vkGetMemoryHostPointerPropertiesEXT host_props,
         const VkPhysicalDeviceMemoryProperties *mp, uint8_t *host, unsigned *bad)
{
   (void)physical;
   LOAD(vkCreateBuffer); LOAD(vkGetBufferMemoryRequirements); LOAD(vkAllocateMemory); LOAD(vkBindBufferMemory);
   LOAD(vkMapMemory); LOAD(vkFreeMemory); LOAD(vkDestroyBuffer); LOAD(vkCreateDescriptorSetLayout);
   LOAD(vkCreatePipelineLayout); LOAD(vkCreateShaderModule); LOAD(vkCreateComputePipelines);
   LOAD(vkCreateDescriptorPool); LOAD(vkAllocateDescriptorSets); LOAD(vkUpdateDescriptorSets);
   LOAD(vkDestroyDescriptorSetLayout); LOAD(vkDestroyPipelineLayout); LOAD(vkDestroyShaderModule);
   LOAD(vkDestroyPipeline); LOAD(vkDestroyDescriptorPool); LOAD(vkResetCommandBuffer); LOAD(vkBeginCommandBuffer);
   LOAD(vkEndCommandBuffer); LOAD(vkCmdCopyBuffer); LOAD(vkCmdPipelineBarrier); LOAD(vkCmdBindPipeline);
   LOAD(vkCmdBindDescriptorSets); LOAD(vkCmdDispatch); LOAD(vkQueueSubmit); LOAD(vkQueueWaitIdle);

   /* 0: the imported pages, 1: the shader's output and the source of the copy */
   VkBuffer buffers[2];
   VkDeviceMemory memories[2];
   uint32_t *out = NULL;
   for (int b = 0; b < 2; b++) {
      VkExternalMemoryBufferCreateInfo eb = {.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO,
         .handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT};
      VkBufferCreateInfo bci = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .pNext = b ? NULL : &eb,
         .size = DIRTY_SIZE, .usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                      VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT};
      CHECK(vkCreateBuffer(device, &bci, NULL, &buffers[b]));
      VkMemoryRequirements req;
      vkGetBufferMemoryRequirements(device, buffers[b], &req);
      uint32_t bits = req.memoryTypeBits, type = 0;
      VkImportMemoryHostPointerInfoEXT imp = {.sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT,
         .handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, .pHostPointer = host};
      if (!b) {
         VkMemoryHostPointerPropertiesEXT mhp = {.sType = VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT};
         CHECK(host_props(device, VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, host, &mhp));
         bits &= mhp.memoryTypeBits;
      }
      const VkMemoryPropertyFlags want = b ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT : 0;
      while (type < mp->memoryTypeCount && (!(bits & (1u << type)) || (mp->memoryTypes[type].propertyFlags & want) != want))
         type++;
      if (type == mp->memoryTypeCount) { fprintf(stderr, "no memory type\n"); return 1; }
      VkMemoryAllocateInfo mai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .pNext = b ? NULL : &imp,
         .allocationSize = b ? req.size : DIRTY_SIZE, .memoryTypeIndex = type};
      CHECK(vkAllocateMemory(device, &mai, NULL, &memories[b]));
      CHECK(vkBindBufferMemory(device, buffers[b], memories[b], 0));
      if (b) CHECK(vkMapMemory(device, memories[b], 0, VK_WHOLE_SIZE, 0, (void **)&out));
   }

   VkShaderModuleCreateInfo smi = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
      .codeSize = sizeof(ubostale_spv), .pCode = ubostale_spv};
   VkShaderModule module;
   CHECK(vkCreateShaderModule(device, &smi, NULL, &module));
   const unsigned rounds = 2000;
   for (int dynamic = 1; dynamic >= 0; dynamic--) {
      const VkDescriptorType ubo = dynamic ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
      const VkDescriptorSetLayoutBinding binds[2] = {{0, ubo, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL},
         {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL}};
      VkDescriptorSetLayoutCreateInfo dli = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
         .bindingCount = 2, .pBindings = binds};
      VkDescriptorSetLayout dsl;
      CHECK(vkCreateDescriptorSetLayout(device, &dli, NULL, &dsl));
      VkPipelineLayoutCreateInfo pli = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
         .setLayoutCount = 1, .pSetLayouts = &dsl};
      VkPipelineLayout layout;
      CHECK(vkCreatePipelineLayout(device, &pli, NULL, &layout));
      VkComputePipelineCreateInfo cpi = {.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .layout = layout,
         .stage = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT,
                   .module = module, .pName = "main"}};
      VkPipeline pipeline;
      CHECK(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &cpi, NULL, &pipeline));
      const VkDescriptorPoolSize sizes[2] = {{ubo, 1}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}};
      VkDescriptorPoolCreateInfo dpi = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 1,
         .poolSizeCount = 2, .pPoolSizes = sizes};
      VkDescriptorPool dpool;
      CHECK(vkCreateDescriptorPool(device, &dpi, NULL, &dpool));
      VkDescriptorSetAllocateInfo dai = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = dpool,
         .descriptorSetCount = 1, .pSetLayouts = &dsl};
      VkDescriptorSet set;
      CHECK(vkAllocateDescriptorSets(device, &dai, &set));

      unsigned stale = 0, copied = 0;
      for (uint32_t k = 1; k <= rounds; k++) {
         const uint32_t at = (k & 1) * UBO_STRIDE, from = DIRTY_SIZE / 2;
         const VkDescriptorBufferInfo bi[2] = {{buffers[0], dynamic ? 0 : at, UBO_SIZE}, {buffers[1], 0, UBO_SIZE}};
         const VkWriteDescriptorSet w[2] = {
            {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .dstBinding = 0, .descriptorCount = 1,
             .descriptorType = ubo, .pBufferInfo = &bi[0]},
            {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .dstBinding = 1, .descriptorCount = 1,
             .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &bi[1]}};
         volatile uint32_t *rows = (uint32_t *)(host + at);
         for (uint32_t i = 0; i < UBO_CPU_ROWS * 4; i++) rows[i] = k * 0x01000193u + i;
         for (uint32_t i = UBO_CPU_ROWS * 4; i < UBO_ROWS * 4; i++) out[from / 4 + i] = k * 0x9e3779b1u + i;
         if (!dynamic || k == 1) vkUpdateDescriptorSets(device, 2, w, 0, NULL);

         VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
            .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
         CHECK(vkResetCommandBuffer(cmd, 0));
         CHECK(vkBeginCommandBuffer(cmd, &begin));
         const VkBufferCopy copy = {from + UBO_CPU_ROWS * 16, at + UBO_CPU_ROWS * 16, UBO_SIZE - UBO_CPU_ROWS * 16};
         vkCmdCopyBuffer(cmd, buffers[1], buffers[0], 1, &copy);
         VkMemoryBarrier mb = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
            .dstAccessMask = VK_ACCESS_UNIFORM_READ_BIT};
         vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &mb, 0, NULL,
                              0, NULL);
         vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
         vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &set, dynamic, &at);
         vkCmdDispatch(cmd, 1, 1, 1);
         mb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
         mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
         vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0,
                              NULL);
         CHECK(vkEndCommandBuffer(cmd));
         VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd};
         CHECK(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
         CHECK(vkQueueWaitIdle(queue));

         unsigned cpu = 0, gpu = 0;
         for (uint32_t i = 0; i < UBO_CPU_ROWS * 4; i++) cpu += out[i] != k * 0x01000193u + i;
         for (uint32_t i = UBO_CPU_ROWS * 4; i < UBO_ROWS * 4; i++) gpu += out[i] != k * 0x9e3779b1u + i;
         stale += cpu != 0;
         copied += gpu != 0;
      }
      printf("UBO %s: %u rounds, %u with old CPU rows, %u with a wrong copied row%s\n", dynamic ? "dynamic" : "static",
             rounds, stale, copied, stale || copied ? " BAD" : "");
      *bad += stale || copied;
      vkDestroyDescriptorPool(device, dpool, NULL);
      vkDestroyPipeline(device, pipeline, NULL);
      vkDestroyPipelineLayout(device, layout, NULL);
      vkDestroyDescriptorSetLayout(device, dsl, NULL);
   }
   vkDestroyShaderModule(device, module, NULL);
   for (int b = 0; b < 2; b++) {
      vkDestroyBuffer(device, buffers[b], NULL);
      vkFreeMemory(device, memories[b], NULL);
   }
   return 0;
}

int
main(int argc, char **argv)
{
   setbuf(stdout, NULL);
   if (argc < 2) {
      fprintf(stderr, "usage: %s driver [MiB [rounds]]\n", argv[0]);
      return 2;
   }
   const size_t size = (argc > 2 ? strtoul(argv[2], NULL, 10) : 16) << 20;
   const unsigned rounds = argc > 3 ? strtoul(argv[3], NULL, 10) : 4;
   if (!size || !rounds)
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
      .pApplicationName = "g2_hostimport", .apiVersion = VK_API_VERSION_1_3};
   VkInstanceCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
      .pApplicationInfo = &app};
   VkInstance instance;
   CHECK(create(&ici, NULL, &instance));
   LOAD(vkEnumeratePhysicalDevices); LOAD(vkGetPhysicalDeviceMemoryProperties);
   LOAD(vkEnumerateDeviceExtensionProperties); LOAD(vkGetPhysicalDeviceProperties2);
   LOAD(vkGetPhysicalDeviceExternalBufferProperties); LOAD(vkGetDeviceProcAddr);
   LOAD(vkCreateDevice); LOAD(vkGetDeviceQueue); LOAD(vkGetBufferDeviceAddress);
   LOAD(vkCreateBuffer); LOAD(vkGetBufferMemoryRequirements); LOAD(vkAllocateMemory);
   LOAD(vkBindBufferMemory); LOAD(vkFreeMemory); LOAD(vkDestroyBuffer); LOAD(vkCreateCommandPool);
   LOAD(vkAllocateCommandBuffers); LOAD(vkBeginCommandBuffer); LOAD(vkEndCommandBuffer);
   LOAD(vkResetCommandBuffer); LOAD(vkCmdCopyBuffer); LOAD(vkCmdPipelineBarrier);
   LOAD(vkQueueSubmit); LOAD(vkQueueWaitIdle); LOAD(vkDestroyCommandPool);
   LOAD(vkDestroyDevice); LOAD(vkDestroyInstance);

   uint32_t count = 1;
   VkPhysicalDevice physical;
   CHECK(vkEnumeratePhysicalDevices(instance, &count, &physical));
   if (!count) return 1;

   uint32_t n_ext = 0;
   CHECK(vkEnumerateDeviceExtensionProperties(physical, NULL, &n_ext, NULL));
   VkExtensionProperties *ext = calloc(n_ext, sizeof(*ext));
   if (!ext) return 1;
   CHECK(vkEnumerateDeviceExtensionProperties(physical, NULL, &n_ext, ext));
   int have = 0;
   for (uint32_t i = 0; i < n_ext; i++)
      have |= !strcmp(ext[i].extensionName, VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME);
   printf("EXT %s %s\n", VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME, have ? "yes" : "no");
   if (!have) return 3;

   VkPhysicalDeviceExternalMemoryHostPropertiesEXT hp = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_MEMORY_HOST_PROPERTIES_EXT};
   VkPhysicalDeviceProperties2 p2 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, .pNext = &hp};
   vkGetPhysicalDeviceProperties2(physical, &p2);
   printf("DEVICE %s minImportedHostPointerAlignment %llu\n", p2.properties.deviceName,
          (unsigned long long)hp.minImportedHostPointerAlignment);

   const VkBufferUsageFlags usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
                                    VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                                    VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
   VkPhysicalDeviceExternalBufferInfo ebi = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_BUFFER_INFO,
      .usage = usage, .handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT};
   VkExternalBufferProperties ebp = {.sType = VK_STRUCTURE_TYPE_EXTERNAL_BUFFER_PROPERTIES};
   vkGetPhysicalDeviceExternalBufferProperties(physical, &ebi, &ebp);
   printf("EXTBUF features 0x%x compatible 0x%x exportFromImported 0x%x\n",
          ebp.externalMemoryProperties.externalMemoryFeatures,
          ebp.externalMemoryProperties.compatibleHandleTypes,
          ebp.externalMemoryProperties.exportFromImportedHandleTypes);

   float priority = 1;
   VkDeviceQueueCreateInfo qci = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
      .queueFamilyIndex = 0, .queueCount = 1, .pQueuePriorities = &priority};
   VkPhysicalDeviceBufferDeviceAddressFeatures bda = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES, .bufferDeviceAddress = VK_TRUE};
   const char *exts[] = {VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME};
   VkDeviceCreateInfo dci = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &bda,
      .queueCreateInfoCount = 1, .pQueueCreateInfos = &qci,
      .enabledExtensionCount = 1, .ppEnabledExtensionNames = exts};
   VkDevice device;
   CHECK(vkCreateDevice(physical, &dci, NULL, &device));
   PFN_vkGetMemoryHostPointerPropertiesEXT host_props =
      (PFN_vkGetMemoryHostPointerPropertiesEXT)vkGetDeviceProcAddr(device, "vkGetMemoryHostPointerPropertiesEXT");
   if (!host_props) { fprintf(stderr, "no vkGetMemoryHostPointerPropertiesEXT\n"); return 1; }
   VkQueue queue;
   vkGetDeviceQueue(device, 0, 0, &queue);
   VkPhysicalDeviceMemoryProperties mp;
   vkGetPhysicalDeviceMemoryProperties(physical, &mp);

   uint8_t *host = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
   if (host == MAP_FAILED) { perror("mmap"); return 1; }
   volatile uint8_t sink = 0;
   for (size_t i = 0; i < size; i += 4096) sink ^= host[i];
   printf("HOST %p %zu MiB\n", (void *)host, size >> 20);

   VkCommandPoolCreateInfo pci = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, .queueFamilyIndex = 0};
   VkCommandPool pool;
   CHECK(vkCreateCommandPool(device, &pci, NULL, &pool));
   VkCommandBufferAllocateInfo cai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool = pool, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1};
   VkCommandBuffer cmd;
   CHECK(vkAllocateCommandBuffers(device, &cai, &cmd));

   VkBuffer buffer = VK_NULL_HANDLE;
   VkDeviceMemory memory = VK_NULL_HANDLE;
   const size_t half = size / 2, piece = half / 2;
   unsigned bad = 0;
   int forced = 0;
   for (unsigned r = 0; r < rounds; r++) {
      if (r == 0 || r == rounds - 1) {
         if (buffer) {
            vkDestroyBuffer(device, buffer, NULL);
            vkFreeMemory(device, memory, NULL);
         }
         VkMemoryHostPointerPropertiesEXT mhp = {.sType = VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT};
         CHECK(host_props(device, VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, host, &mhp));
         VkExternalMemoryBufferCreateInfo eb = {.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO,
            .handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT};
         VkBufferCreateInfo bci = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .pNext = &eb, .size = size,
            .usage = usage};
         CHECK(vkCreateBuffer(device, &bci, NULL, &buffer));
         VkMemoryRequirements req;
         vkGetBufferMemoryRequirements(device, buffer, &req);
         uint32_t bits = mhp.memoryTypeBits & req.memoryTypeBits;
         printf("IMPORT host types 0x%x buffer types 0x%x size %llu align %llu\n", mhp.memoryTypeBits,
                req.memoryTypeBits, (unsigned long long)req.size, (unsigned long long)req.alignment);
         if (!bits) {
            /* The vendor driver (r56p0): host pointers only in type 1, buffers only in types 8 and 14. Import the memory
             * alone, for the trace of what it asks of the kernel. */
            printf("IMPORT impossible: no common memory type\n");
            if (!getenv("HOSTIMPORT_FORCE") || !mhp.memoryTypeBits) return 1;
            bits = mhp.memoryTypeBits;
            forced = 1;
         }
         uint32_t type = 0;
         while (!(bits & (1u << type))) type++;
         VkMemoryAllocateFlagsInfo af = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO,
            .flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT};
         VkImportMemoryHostPointerInfoEXT imp = {.sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT,
            .pNext = &af, .handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT,
            .pHostPointer = host};
         VkMemoryAllocateInfo mai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .pNext = &imp,
            .allocationSize = size, .memoryTypeIndex = type};
         fprintf(stderr, "-- import\n");
         const double t0 = now_us();
         CHECK(vkAllocateMemory(device, &mai, NULL, &memory));
         const double t1 = now_us();
         fprintf(stderr, "-- imported\n");
         if (forced) {
            printf("IMPORT type %u without a buffer, us %.0f\n", type, t1 - t0);
            vkFreeMemory(device, memory, NULL);
            return 1;
         }
         CHECK(vkBindBufferMemory(device, buffer, memory, 0));
         VkBufferDeviceAddressInfo di = {.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, .buffer = buffer};
         printf("IMPORT type %u flags 0x%x us %.0f gpu_va 0x%llx\n", type, mp.memoryTypes[type].propertyFlags,
                t1 - t0, (unsigned long long)vkGetBufferDeviceAddress(device, &di));
      }
      uint32_t *src = (uint32_t *)host, *dst = (uint32_t *)(host + half);
      for (size_t i = 0; i < half / 4; i++) src[i] = (uint32_t)i * 2654435761u + r;
      cache_clean(src, half);
      VkCommandBufferBeginInfo bi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
         .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
      CHECK(vkResetCommandBuffer(cmd, 0));
      CHECK(vkBeginCommandBuffer(cmd, &bi));
      const VkBufferCopy cp[2] = {{0, half, piece}, {piece, half + piece, half - piece}};
      vkCmdCopyBuffer(cmd, buffer, buffer, 2, cp);
      VkMemoryBarrier mb = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
         .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
      CHECK(vkEndCommandBuffer(cmd));
      VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd};
      const double t0 = now_us();
      CHECK(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
      CHECK(vkQueueWaitIdle(queue));
      const double t1 = now_us();
      cache_clean_inv(dst, half);
      size_t wrong = 0, first = 0;
      for (size_t i = 0; i < half / 4; i++)
         if (dst[i] != (uint32_t)i * 2654435761u + r && !wrong++) first = i;
      printf("ROUND %u copy_us %.0f wrong %zu%s\n", r, t1 - t0, wrong, wrong ? " BAD" : "");
      if (wrong) printf("  first at %zu: 0x%x\n", first * 4, dst[first]), bad++;
   }
   vkDestroyBuffer(device, buffer, NULL);
   vkFreeMemory(device, memory, NULL);

   for (int race = 0; race < 2; race++) {
      VkMemoryHostPointerPropertiesEXT mhp = {.sType = VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT};
      CHECK(host_props(device, VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, host, &mhp));
      VkImportMemoryHostPointerInfoEXT imp = {.sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT,
         .handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, .pHostPointer = host};
      VkMemoryAllocateInfo mai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .pNext = &imp,
         .allocationSize = DIRTY_SIZE, .memoryTypeIndex = (uint32_t)__builtin_ctz(mhp.memoryTypeBits)};
      uint32_t *at = (uint32_t *)host;
      pthread_t thread;
      if (race && pthread_create(&thread, NULL, race_thread, at)) return 1;
      unsigned lost = 0;
      for (uint32_t k = 1; k <= 200; k++) {
         CHECK(vkAllocateMemory(device, &mai, NULL, &memory));
         if (!race)
            for (size_t i = 0; i < DIRTY_SIZE / 4; i++) at[i] = k * 0x01000193u + (uint32_t)i;
         vkFreeMemory(device, memory, NULL);
         if (!race)
            for (size_t i = 0; i < DIRTY_SIZE / 4; i++) lost += at[i] != k * 0x01000193u + (uint32_t)i;
      }
      if (race) {
         atomic_store(&race_stop, 1);
         pthread_join(thread, NULL);
         printf("RACE lost %u\n", race_lost);
      } else {
         printf("DIRTY 200 frees, words lost %u%s\n", lost, lost ? " BAD" : "");
         bad += lost != 0;
      }
   }
   if (ubo_test(get, instance, physical, device, queue, cmd, host_props, &mp, host, &bad)) return 1;
   vkDestroyCommandPool(device, pool, NULL);
   vkDestroyDevice(device, NULL);
   vkDestroyInstance(instance, NULL);
   munmap(host, size);
   printf("RESULT %s\n", bad ? "FAIL" : "OK");
   return bad != 0;
}
