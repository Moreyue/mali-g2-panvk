/* Images and buffers that share memory without VK_IMAGE_CREATE_ALIAS_BIT, one at a time, as transient targets do.
 *
 * usage: vulkan_alias <driver.so>
 * reuse: image A is cleared, a smaller image B on the same memory is cleared to something else, A is cleared to what it
 *        held first (its layout undefined each time) and read back. A driver that leaves out tiles that have not
 *        changed since A last was written keeps what B left.
 * late:  the same, but B is bound to the memory after A has been rendered to.
 * replay: a command buffer that clears A, recorded and run; a buffer is bound to the memory of A (and not used); A gets
 *        something else by a copy; the first command buffer runs again.
 * bind:  a buffer is filled, an image is bound to its memory and not used, the buffer is read back.
 * Prints ALIAS_RESULT bad=<n>.
 */
#define _POSIX_C_SOURCE 200809L
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(call) do { VkResult r_ = (call); if (r_ != VK_SUCCESS) { \
   fprintf(stderr, "%s failed: %d\n", #call, r_); exit(1); } } while (0)
#define FUNCS(F) \
   F(vkGetDeviceQueue) F(vkCreateBuffer) F(vkGetBufferMemoryRequirements) F(vkAllocateMemory) F(vkBindBufferMemory) \
   F(vkMapMemory) F(vkCreateImage) F(vkGetImageMemoryRequirements) F(vkBindImageMemory) F(vkCreateImageView) \
   F(vkDestroyImage) F(vkCreateRenderPass) F(vkCreateFramebuffer) F(vkCreateCommandPool) F(vkAllocateCommandBuffers) \
   F(vkBeginCommandBuffer) F(vkEndCommandBuffer) F(vkCmdPipelineBarrier) F(vkCmdBeginRenderPass) F(vkCmdEndRenderPass) \
   F(vkCmdCopyImageToBuffer) F(vkCmdCopyBufferToImage) F(vkCmdCopyBuffer) F(vkCmdFillBuffer) F(vkQueueSubmit) F(vkQueueWaitIdle)
#define F(n) static PFN_##n n;
FUNCS(F)
#undef F

static VkDevice device;
static VkQueue queue;
static VkPhysicalDeviceMemoryProperties mp;
static VkCommandBuffer cmd;
static VkRenderPass pass;
#define A 256
#define BYTES (4u << 20)

typedef struct { VkImage image; VkImageView view; VkFramebuffer fb; uint32_t span; } Target;

static VkDeviceMemory
memory(uint32_t bits, VkMemoryPropertyFlags want, VkDeviceSize size)
{
   uint32_t t = 0;
   while (t + 1 < mp.memoryTypeCount && (!(bits & (1u << t)) || (mp.memoryTypes[t].propertyFlags & want) != want)) t++;
   VkMemoryAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = size, .memoryTypeIndex = t};
   VkDeviceMemory m;
   CHECK(vkAllocateMemory(device, &ai, NULL, &m));
   return m;
}
static VkBuffer
buffer(VkDeviceSize size)
{
   VkBufferCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size,
      .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT};
   VkBuffer b;
   CHECK(vkCreateBuffer(device, &ci, NULL, &b));
   return b;
}
static VkImageUsageFlags usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
static Target
target(uint32_t span, VkDeviceMemory m)
{
   Target t = {.span = span};
   VkImageCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D,
      .format = VK_FORMAT_R8G8B8A8_UNORM, .extent = {span, span, 1}, .mipLevels = 1, .arrayLayers = 1,
      .samples = VK_SAMPLE_COUNT_1_BIT, .tiling = VK_IMAGE_TILING_OPTIMAL,
      .usage = usage};
   CHECK(vkCreateImage(device, &ici, NULL, &t.image));
   VkMemoryRequirements mr;
   vkGetImageMemoryRequirements(device, t.image, &mr);
   if (mr.size > BYTES) { fprintf(stderr, "image too large\n"); exit(1); }
   CHECK(vkBindImageMemory(device, t.image, m, 0));
   VkImageViewCreateInfo vci = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = t.image,
      .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = ici.format, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
   CHECK(vkCreateImageView(device, &vci, NULL, &t.view));
   VkFramebufferCreateInfo fci = {.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = pass, .attachmentCount = 1,
      .pAttachments = &t.view, .width = span, .height = span, .layers = 1};
   CHECK(vkCreateFramebuffer(device, &fci, NULL, &t.fb));
   return t;
}
static void
begin(void)
{
   VkCommandBufferBeginInfo bi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
   CHECK(vkBeginCommandBuffer(cmd, &bi));
}
static void
end(void)
{
   CHECK(vkEndCommandBuffer(cmd));
   VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd};
   CHECK(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
   CHECK(vkQueueWaitIdle(queue));
}
static void
all(void)
{
   VkMemoryBarrier m = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT,
      .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
   vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT | VK_PIPELINE_STAGE_HOST_BIT,
                        0, 1, &m, 0, NULL, 0, NULL);
}
static void
clear(const Target *t, float r, float g, float b)
{
   const VkClearValue v = {.color.float32 = {r, g, b, 1.0f}};
   VkRenderPassBeginInfo rbi = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = pass, .framebuffer = t->fb,
      .renderArea = {{0, 0}, {t->span, t->span}}, .clearValueCount = 1, .pClearValues = &v};
   all();
   vkCmdBeginRenderPass(cmd, &rbi, VK_SUBPASS_CONTENTS_INLINE);
   vkCmdEndRenderPass(cmd);
   all();
}

static void
read_back(const Target *t, VkBuffer back)
{
   VkBufferImageCopy r = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {t->span, t->span, 1}};
   vkCmdCopyImageToBuffer(cmd, t->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, back, 1, &r);
   all();
}

int
main(int argc, char **argv)
{
   void *library = argc > 1 ? dlopen(argv[1], RTLD_NOW | RTLD_LOCAL) : NULL;
   if (!library) { fprintf(stderr, "usage: %s driver.so (%s)\n", argv[0], argc > 1 ? dlerror() : ""); return 2; }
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
   VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "g2_alias", .apiVersion = VK_API_VERSION_1_1};
   VkInstanceCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
   VkInstance instance;
   CHECK(create(&ici, NULL, &instance));
#define I(n) PFN_##n n = (PFN_##n)get(instance, #n)
   I(vkEnumeratePhysicalDevices); I(vkGetPhysicalDeviceMemoryProperties); I(vkCreateDevice); I(vkGetDeviceProcAddr);
   uint32_t n = 1;
   VkPhysicalDevice physical;
   VkResult en = vkEnumeratePhysicalDevices(instance, &n, &physical);
   if (en != VK_SUCCESS && en != VK_INCOMPLETE) return 1;
   vkGetPhysicalDeviceMemoryProperties(physical, &mp);
   float prio = 1.0f;
   VkDeviceQueueCreateInfo qi = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &prio};
   VkDeviceCreateInfo di = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi};
   CHECK(vkCreateDevice(physical, &di, NULL, &device));
#define F(f) f = (PFN_##f)vkGetDeviceProcAddr(device, #f); if (!f) { fprintf(stderr, "%s missing\n", #f); return 1; }
   FUNCS(F)
#undef F
   vkGetDeviceQueue(device, 0, 0, &queue);
   VkCommandPoolCreateInfo cpi = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};
   VkCommandPool cp;
   CHECK(vkCreateCommandPool(device, &cpi, NULL, &cp));
   VkCommandBufferAllocateInfo cai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1};
   CHECK(vkAllocateCommandBuffers(device, &cai, &cmd));
   VkAttachmentDescription att = {.format = VK_FORMAT_R8G8B8A8_UNORM, .samples = VK_SAMPLE_COUNT_1_BIT,
      .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
      .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE, .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
      .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED, .finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL};
   VkAttachmentReference ref = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
   VkSubpassDescription sub = {.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS, .colorAttachmentCount = 1, .pColorAttachments = &ref};
   VkRenderPassCreateInfo rpi = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, .attachmentCount = 1, .pAttachments = &att,
      .subpassCount = 1, .pSubpasses = &sub};
   CHECK(vkCreateRenderPass(device, &rpi, NULL, &pass));

   uint32_t *map, bad = 0, wrong;
   VkMemoryRequirements mr;
   VkBuffer back = buffer(BYTES);
   vkGetBufferMemoryRequirements(device, back, &mr);
   VkDeviceMemory bm = memory(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, mr.size);
   CHECK(vkBindBufferMemory(device, back, bm, 0));
   CHECK(vkMapMemory(device, bm, 0, VK_WHOLE_SIZE, 0, (void **)&map));

   for (uint32_t span = 64; span <= 192; span += 64) {
      VkDeviceMemory m = memory(~0u, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, BYTES);
      const Target a = target(A, m), b = target(span, m);
      begin(); clear(&a, 0, 0, 1); end();
      begin(); clear(&b, 1, 1, 0); end();
      begin(); clear(&a, 0, 0, 1); read_back(&a, back); end();
      wrong = 0;
      for (uint32_t i = 0; i < A * A; i++) wrong += map[i] != 0xffff0000u;
      printf("reuse %u: %u of %u pixels wrong\n", span, wrong, A * A);
      bad += wrong != 0;
   }
   {
      VkDeviceMemory m = memory(~0u, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, BYTES);
      const Target a = target(A, m);
      begin(); clear(&a, 0, 0, 1); end();
      const Target b = target(128, m);
      begin(); clear(&b, 1, 1, 0); end();
      begin(); clear(&a, 0, 0, 1); read_back(&a, back); end();
      wrong = 0;
      for (uint32_t i = 0; i < A * A; i++) wrong += map[i] != 0xffff0000u;
      printf("late: %u of %u pixels wrong\n", wrong, A * A);
      bad += wrong != 0;
   }
   {
      VkDeviceMemory m = memory(~0u, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, BYTES);
      usage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
      const Target a = target(A, m);
      VkCommandBuffer first = cmd;
      begin(); clear(&a, 0, 0, 1); end();
      CHECK(vkAllocateCommandBuffers(device, &cai, &cmd));
      VkBuffer u = buffer(BYTES);
      CHECK(vkBindBufferMemory(device, u, m, 0));
      for (uint32_t i = 0; i < A * A; i++) map[i] = 0xff00ffffu;
      begin(); all();
      VkImageMemoryBarrier ib = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT,
         .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
         .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
         .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = a.image,
         .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &ib);
      VkBufferImageCopy r = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {A, A, 1}};
      vkCmdCopyBufferToImage(cmd, back, a.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
      all(); end();
      VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &first};
      CHECK(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
      CHECK(vkQueueWaitIdle(queue));
      begin(); all(); read_back(&a, back); end();
      wrong = 0;
      for (uint32_t i = 0; i < A * A; i++) wrong += map[i] != 0xffff0000u;
      printf("replay: %u of %u pixels wrong\n", wrong, A * A);
      bad += wrong != 0;
      usage &= ~VK_IMAGE_USAGE_TRANSFER_DST_BIT;
   }
   {
      VkDeviceMemory m = memory(~0u, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, BYTES);
      VkBuffer u = buffer(BYTES);
      CHECK(vkBindBufferMemory(device, u, m, 0));
      begin(); vkCmdFillBuffer(cmd, u, 0, BYTES, 0x5a5a5a5au); all(); end();
      target(A, m);
      VkBufferCopy r = {0, 0, BYTES};
      begin(); all(); vkCmdCopyBuffer(cmd, u, back, 1, &r); all(); end();
      wrong = 0;
      for (uint32_t i = 0; i < BYTES / 4; i++) wrong += map[i] != 0x5a5a5a5au;
      printf("bind: %u of %u words wrong\n", wrong, BYTES / 4);
      bad += wrong != 0;
   }
   printf("ALIAS_RESULT bad=%u\n", bad);
   return bad != 0;
}
