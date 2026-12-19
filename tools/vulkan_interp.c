/* The driver's frame generation (panvk_g2_interp.c) on frames from a file: how good and how fast it is.
 *
 * usage: vulkan_interp driver.so W H FRAMES.rgba COUNT OUT.rgba|- [vectors]
 *        vulkan_interp driver.so W H - COUNT OUT.rgba|- [vectors]        moving noise made here instead of a file
 * FRAMES.rgba holds COUNT consecutive frames, 4 bytes per pixel. The even ones play the game's frames; the frame made
 * between each two of them is compared with the real odd one. Prints the PSNR against it, and for comparison that of
 * showing the earlier frame again and of the plain average of the two; then the GPU time of one frame.
 * OUT.rgba receives the made frames.
 */
#include "panvk_g2_interp.h"

#ifdef __ANDROID__
#include <hardware/hwvulkan.h>
#endif
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(call) do { VkResult r_ = (call); if (r_ != VK_SUCCESS) { \
   fprintf(stderr, "%s failed: %d\n", #call, r_); return 1; } } while (0)
#define LOAD(name) PFN_##name name = (PFN_##name)get(instance, #name); \
   if (!name) { fprintf(stderr, "%s missing\n", #name); return 1; }
#define LOADD(name) PFN_##name name = (PFN_##name)vkGetDeviceProcAddr(device, #name); \
   if (!name) { fprintf(stderr, "%s missing\n", #name); return 1; }

static uint32_t
hash(uint32_t x, uint32_t y)
{
   uint32_t h = x * 374761393u + y * 668265263u;
   h = (h ^ (h >> 13)) * 1274126177u;
   return h ^ (h >> 16);
}

/* Smooth noise of three sizes: structure for a motion search at every level of a pyramid. */
static float
noise(float x, float y, uint32_t seed)
{
   float sum = 0, weight = 0;
   static const float cell[3] = {90, 23, 7}, amp[3] = {1.0f, 0.8f, 0.5f};
   x += 8192; y += 8192;
   for (int o = 0; o < 3; o++) {
      float fx = x / cell[o], fy = y / cell[o];
      uint32_t cx = fx, cy = fy, s = seed + o * 7919;
      fx -= cx; fy -= cy;
      fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
      float a = hash(cx, cy + s) & 255, b = hash(cx + 1, cy + s) & 255;
      float d = hash(cx, cy + 1 + s) & 255, e = hash(cx + 1, cy + 1 + s) & 255;
      sum += amp[o] * ((a * (1 - fx) + b * fx) * (1 - fy) + (d * (1 - fx) + e * fx) * fy);
      weight += amp[o];
   }
   return sum / weight;
}

/* A background that pans, a disc that crosses it, and a bar that stays where it is. */
static void
make_frame(uint8_t *out, uint32_t w, uint32_t h, uint32_t frame)
{
   const float cx = w * 0.3f + 11.0f * frame, cy = h * 0.5f - 4.0f * frame, r = h * 0.18f;
   for (uint32_t y = 0; y < h; y++) {
      for (uint32_t x = 0; x < w; x++, out += 4) {
         const bool disc = (x - cx) * (x - cx) + (y - cy) * (y - cy) < r * r;
         const bool bar = y > h * 0.92f && x > w * 0.1f && x < w * 0.5f;
         const float v = bar ? ((x / 12 + y / 12) & 1 ? 235 : 20)
                         : disc ? noise(x - cx, y - cy, 77777)
                                : noise(x + 6.0f * frame, y + 2.5f * frame, 1);
         out[0] = v;
         out[1] = disc ? 255 - v : v * 0.8f;
         out[2] = disc ? 60 : v * 0.6f + 40;
         out[3] = 255;
      }
   }
}

static double
psnr(const uint8_t *a, const uint8_t *b, const uint8_t *c, size_t pixels)
{
   /* c: compare a with the average of b and c instead of with b */
   double sum = 0;
   for (size_t i = 0; i < pixels * 4; i++) {
      if (i % 4 == 3)
         continue;
      const double d = a[i] - (c ? (b[i] + c[i]) * 0.5 : b[i]);
      sum += d * d;
   }
   return sum ? 10 * log10(255.0 * 255.0 * pixels * 3 / sum) : 99;
}

int
main(int argc, char **argv)
{
   setbuf(stdout, NULL);
   if (argc < 7) {
      fprintf(stderr, "usage: %s driver W H FRAMES.rgba|- COUNT OUT.rgba|- [vectors]\n", argv[0]);
      return 2;
   }
   const uint32_t w = strtoul(argv[2], NULL, 10), h = strtoul(argv[3], NULL, 10);
   const uint32_t count = strtoul(argv[5], NULL, 10);
   const size_t size = (size_t)w * h * 4;

   void *library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
   if (!library) { fprintf(stderr, "%s\n", dlerror()); return 1; }
   PFN_vkGetInstanceProcAddr get = (PFN_vkGetInstanceProcAddr)dlsym(library, "vk_icdGetInstanceProcAddr");
   if (!get) get = (PFN_vkGetInstanceProcAddr)dlsym(library, "vkGetInstanceProcAddr");
   PFN_vkCreateInstance create = NULL;
#ifdef __ANDROID__
   if (!get) {
      hwvulkan_module_t *module = dlsym(library, HAL_MODULE_INFO_SYM_AS_STR);
      hwvulkan_device_t *hal = NULL;
      if (!module || module->common.methods->open(&module->common, HWVULKAN_DEVICE_0, (hw_device_t **)&hal))
         return 1;
      get = hal->GetInstanceProcAddr;
      create = hal->CreateInstance;
   }
#endif
   if (!get) { fprintf(stderr, "no entry point\n"); return 1; }
   if (!create) create = (PFN_vkCreateInstance)get(NULL, "vkCreateInstance");
   VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
      .pApplicationName = "g2_interp", .apiVersion = VK_API_VERSION_1_3};
   VkInstanceCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
   VkInstance instance;
   CHECK(create(&ici, NULL, &instance));
   LOAD(vkEnumeratePhysicalDevices); LOAD(vkGetPhysicalDeviceMemoryProperties); LOAD(vkGetPhysicalDeviceProperties);
   LOAD(vkCreateDevice); LOAD(vkGetDeviceProcAddr);
   uint32_t n = 1;
   VkPhysicalDevice physical;
   VkResult found = vkEnumeratePhysicalDevices(instance, &n, &physical);
   if (found < 0 || !n) { fprintf(stderr, "no device: %d\n", found); return 1; }
   VkPhysicalDeviceProperties props;
   vkGetPhysicalDeviceProperties(physical, &props);
   printf("DEVICE %s\n", props.deviceName);
   VkPhysicalDeviceMemoryProperties memory;
   vkGetPhysicalDeviceMemoryProperties(physical, &memory);

   float priority = 1;
   VkDeviceQueueCreateInfo qci = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1,
      .pQueuePriorities = &priority};
   VkPhysicalDeviceVulkan13Features f13 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
      .synchronization2 = VK_TRUE, .dynamicRendering = VK_TRUE};
   const char *extensions[] = {"VK_KHR_push_descriptor"};
   VkDeviceCreateInfo dci = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &f13, .queueCreateInfoCount = 1,
      .pQueueCreateInfos = &qci, .enabledExtensionCount = 1, .ppEnabledExtensionNames = extensions};
   VkDevice device;
   CHECK(vkCreateDevice(physical, &dci, NULL, &device));
   struct vk_device_dispatch_table t;
#define X(name) t.name = (PFN_vk##name)vkGetDeviceProcAddr(device, "vk" #name); \
   if (!t.name) { fprintf(stderr, "vk" #name " missing\n"); return 1; }
   INTERP_FUNCTIONS(X)
#undef X
   LOADD(vkGetDeviceQueue); LOADD(vkCreateCommandPool); LOADD(vkAllocateCommandBuffers); LOADD(vkBeginCommandBuffer);
   LOADD(vkEndCommandBuffer); LOADD(vkQueueSubmit); LOADD(vkQueueWaitIdle); LOADD(vkCmdCopyBufferToImage);
   LOADD(vkCmdCopyImageToBuffer); LOADD(vkGetImageMemoryRequirements); LOADD(vkGetBufferMemoryRequirements);
   LOADD(vkBindImageMemory); LOADD(vkBindBufferMemory);
   VkQueue queue;
   vkGetDeviceQueue(device, 0, 0, &queue);

   /* The two frames, the made one, and a buffer for the way in and out. */
   const VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
   VkImage image[3];
   VkImageView view[3];
   for (int i = 0; i < 3; i++) {
      VkImageCreateInfo info = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D,
         .format = format, .extent = {w, h, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT,
         .usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                  VK_IMAGE_USAGE_TRANSFER_DST_BIT};
      CHECK(t.CreateImage(device, &info, NULL, &image[i]));
      VkMemoryRequirements req;
      vkGetImageMemoryRequirements(device, image[i], &req);
      VkMemoryAllocateInfo alloc = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size,
         .memoryTypeIndex = __builtin_ctz(req.memoryTypeBits)};
      VkDeviceMemory mem;
      CHECK(t.AllocateMemory(device, &alloc, NULL, &mem));
      CHECK(vkBindImageMemory(device, image[i], mem, 0));
      VkImageViewCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = image[i],
         .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = format,
         .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
      CHECK(t.CreateImageView(device, &vi, NULL, &view[i]));
   }
   VkBufferCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size,
      .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT};
   VkBuffer buffer;
   CHECK(t.CreateBuffer(device, &bi, NULL, &buffer));
   VkMemoryRequirements req;
   vkGetBufferMemoryRequirements(device, buffer, &req);
   uint32_t type = 0;
   const VkMemoryPropertyFlags want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
   while (type < memory.memoryTypeCount &&
          (!(req.memoryTypeBits >> type & 1) || (memory.memoryTypes[type].propertyFlags & want) != want))
      type++;
   VkMemoryAllocateInfo alloc = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size,
      .memoryTypeIndex = type};
   VkDeviceMemory mem;
   CHECK(t.AllocateMemory(device, &alloc, NULL, &mem));
   CHECK(vkBindBufferMemory(device, buffer, mem, 0));
   uint8_t *map;
   CHECK(t.MapMemory(device, mem, 0, VK_WHOLE_SIZE, 0, (void **)&map));

   VkCommandPool pool;
   VkCommandPoolCreateInfo pi = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};
   CHECK(vkCreateCommandPool(device, &pi, NULL, &pool));
   VkCommandBuffer cmd;
   VkCommandBufferAllocateInfo ca = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = pool,
      .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1};
   CHECK(vkAllocateCommandBuffers(device, &ca, &cmd));
   const VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
   const VkSubmitInfo submit = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd};
   const VkBufferImageCopy copy = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {w, h, 1}};
#define TO_LAYOUT(img, from, to) do { \
   VkImageMemoryBarrier2 b_ = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, \
      .srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, .srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT, \
      .dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, \
      .dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT, .oldLayout = from, .newLayout = to, \
      .image = img, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}}; \
   VkDependencyInfo d_ = {.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .imageMemoryBarrierCount = 1, \
      .pImageMemoryBarriers = &b_}; \
   t.CmdPipelineBarrier2(cmd, &d_); } while (0)

   const struct g2_interp_info info = {.device = device, .table = &t, .memory = &memory,
      .tick_ms = props.limits.timestampPeriod / 1e6, .extent = {w, h}, .format = format,
      .show_vectors = argc > 7 && !strcmp(argv[7], "vectors")};
   struct g2_interp *in = panvk_g2_interp_create(&info);
   if (!in) { fprintf(stderr, "panvk_g2_interp_create failed\n"); return 1; }

   const bool from_file = strcmp(argv[4], "-") != 0, to_file = strcmp(argv[6], "-") != 0;
   FILE *frames = from_file ? fopen(argv[4], "rb") : NULL, *out = to_file ? fopen(argv[6], "wb") : NULL;
   if ((from_file && !frames) || (to_file && !out)) { perror("open"); return 1; }
   uint8_t *real[3]; /* the last even frame, the odd one after it, the even one after that */
   for (int i = 0; i < 3; i++) real[i] = malloc(size);
   double sum[3] = {0}, gpu = 0, parts[G2_INTERP_PARTS] = {0};
   unsigned made = 0;
   for (uint32_t f = 0; f < count; f++) {
      uint8_t *to = real[f == 0 ? 2 : f % 2 ? 1 : 0];
      if (from_file ? fread(to, 1, size, frames) != size : (make_frame(to, w, h, f), false)) break;
      if (f % 2) continue;
      if (f) { uint8_t *swap = real[0]; real[0] = real[2]; real[2] = swap; }
      const unsigned now = f / 2 % 2;
      memcpy(map, real[2], size);
      CHECK(vkBeginCommandBuffer(cmd, &begin));
      TO_LAYOUT(image[now], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
      vkCmdCopyBufferToImage(cmd, buffer, image[now], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
      TO_LAYOUT(image[now], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      CHECK(vkEndCommandBuffer(cmd));
      CHECK(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE));
      CHECK(vkQueueWaitIdle(queue));
      if (!f) continue;
      const unsigned slot = made % G2_INTERP_SLOTS;
      CHECK(vkBeginCommandBuffer(cmd, &begin));
      TO_LAYOUT(image[2], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
      panvk_g2_interp_record(in, cmd, slot, view[!now], f / 2 - 1, view[now], f / 2, view[2]);
      TO_LAYOUT(image[2], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
      vkCmdCopyImageToBuffer(cmd, image[2], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &copy);
      CHECK(vkEndCommandBuffer(cmd));
      CHECK(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE));
      CHECK(vkQueueWaitIdle(queue));
      struct g2_interp_stats stats;
      if (!panvk_g2_interp_stats(in, slot, &stats)) return 1;
      const size_t pixels = (size_t)w * h;
      const double p[3] = {psnr(real[1], map, NULL, pixels), psnr(real[1], real[0], NULL, pixels),
                           psnr(real[1], real[0], real[2], pixels)};
      printf("FRAME %u made %.2f repeated %.2f averaged %.2f dB, left %.4f moving %.0f%%%s, gpu %.3f ms\n", f - 1, p[0],
             p[1], p[2], stats.difference, stats.moving * 100, stats.cut ? " CUT" : "", stats.gpu_ms);
      for (int i = 0; i < 3; i++) sum[i] += p[i];
      gpu += stats.gpu_ms;
      for (int i = 0; i < G2_INTERP_PARTS; i++) parts[i] += stats.part_ms[i];
      made++;
      if (out) fwrite(map, 1, size, out);
   }
   if (out) fclose(out);
   if (made)
      printf("MEAN of %u: made %.2f repeated %.2f averaged %.2f dB, gpu %.3f ms (pyramid %.3f search %.3f smooth %.3f "
             "blend %.3f)\n", made, sum[0] / made, sum[1] / made, sum[2] / made, gpu / made, parts[0] / made,
             parts[1] / made, parts[2] / made, parts[3] / made);
   panvk_g2_interp_destroy(in);
   return made ? 0 : 1;
}
