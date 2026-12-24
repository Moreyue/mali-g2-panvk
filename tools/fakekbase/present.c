/* What gamescope and a game need of the glibc driver to get a picture out, on the stand-in GPU (fakekbase.c):
 *  1. the device: a primary and a render node, both mali0's, and the extensions gamescope refuses to run without;
 *  2. dma-bufs: a storage image made for scan-out is exported, asked about, and imported again;
 *  3. a Wayland swapchain against a compositor in this process, which names mali0 as its device and offers LINEAR and
 *     AFBC, as DroidDeck's does: the buffers must be dma-bufs of a modifier it offered, and frames must keep coming.
 * Pixels are not looked at: nothing draws. Run by check.sh.
 */
#define _GNU_SOURCE
#define VK_USE_PLATFORM_WAYLAND_KHR
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
#include <wayland-client.h>
#include <wayland-server.h>
#include "linux-dmabuf-server.h"

#define FRAMES 60
#define XR24 0x34325258u
#define AR24 0x34325241u
#define AFBC 0x0800000000000051ull /* 16x16, sparse, YTR: any AFBC one does */

static int failures;
#define CHECK(cond, ...) do { const bool ok = (cond); printf("%s ", ok ? "ok  " : "FAIL"); printf(__VA_ARGS__); \
   putchar('\n'); failures += !ok; } while (0)
#define VK(call) do { const VkResult r = (call); if (r != VK_SUCCESS) { printf("FAIL %s: %d\n", #call, r); \
   exit(1); } } while (0)

/* ---- the compositor ---- */

static struct { unsigned dmabufs, commits, bad; uint64_t modifier; struct wl_resource *shown, *pending; } seen;

static void destroy(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static const struct wl_buffer_interface buffer_impl = {destroy};

static void
params_add(struct wl_client *c, struct wl_resource *r, int32_t fd, uint32_t plane, uint32_t offset, uint32_t stride,
           uint32_t hi, uint32_t lo)
{
   seen.modifier = (uint64_t)hi << 32 | lo;
   seen.bad += lseek(fd, 0, SEEK_END) < (off_t)stride * 64;
   close(fd);
}
static void
params_immed(struct wl_client *c, struct wl_resource *r, uint32_t id, int32_t w, int32_t h, uint32_t f, uint32_t flags)
{
   struct wl_resource *b = wl_resource_create(c, &wl_buffer_interface, 1, id);
   wl_resource_set_implementation(b, &buffer_impl, NULL, NULL);
   seen.dmabufs++;
   seen.bad += f != XR24 && f != AR24;
}
static void
params_create(struct wl_client *c, struct wl_resource *r, int32_t w, int32_t h, uint32_t f, uint32_t flags)
{
   seen.bad++;
}
static const struct zwp_linux_buffer_params_v1_interface params_impl = {destroy, params_add, params_create, params_immed};
static const struct zwp_linux_dmabuf_feedback_v1_interface feedback_impl = {destroy};

static void
new_params(struct wl_client *c, struct wl_resource *r, uint32_t id)
{
   wl_resource_set_implementation(wl_resource_create(c, &zwp_linux_buffer_params_v1_interface, 4, id), &params_impl,
                                  NULL, NULL);
}

static void
feedback(struct wl_client *c, struct wl_resource *r, uint32_t id)
{
   struct { uint32_t format, pad; uint64_t modifier; } table[4] = {{XR24, 0, AFBC}, {AR24, 0, AFBC}, {XR24}, {AR24}};
   struct wl_resource *f = wl_resource_create(c, &zwp_linux_dmabuf_feedback_v1_interface, 4, id);
   struct stat st;
   struct wl_array dev, indices;
   const int fd = memfd_create("table", MFD_CLOEXEC);

   wl_resource_set_implementation(f, &feedback_impl, NULL, NULL);
   if (write(fd, table, sizeof(table)) != sizeof(table) || stat("/dev/mali0", &st))
      abort();
   zwp_linux_dmabuf_feedback_v1_send_format_table(f, fd, sizeof(table));
   close(fd);
   wl_array_init(&dev);
   memcpy(wl_array_add(&dev, sizeof(st.st_rdev)), &st.st_rdev, sizeof(st.st_rdev));
   zwp_linux_dmabuf_feedback_v1_send_main_device(f, &dev);
   zwp_linux_dmabuf_feedback_v1_send_tranche_target_device(f, &dev);
   zwp_linux_dmabuf_feedback_v1_send_tranche_flags(f, 0);
   wl_array_init(&indices);
   for (uint16_t i = 0; i < 4; i++)
      *(uint16_t *)wl_array_add(&indices, 2) = i;
   zwp_linux_dmabuf_feedback_v1_send_tranche_formats(f, &indices);
   zwp_linux_dmabuf_feedback_v1_send_tranche_done(f);
   zwp_linux_dmabuf_feedback_v1_send_done(f);
}
static void
surface_feedback(struct wl_client *c, struct wl_resource *r, uint32_t id, struct wl_resource *s)
{
   feedback(c, r, id);
}
static const struct zwp_linux_dmabuf_v1_interface dmabuf_impl = {destroy, new_params, feedback, surface_feedback};
static void
bind_dmabuf(struct wl_client *c, void *data, uint32_t version, uint32_t id)
{
   wl_resource_set_implementation(wl_resource_create(c, &zwp_linux_dmabuf_v1_interface, version, id), &dmabuf_impl,
                                  NULL, NULL);
}

static struct wl_resource *callbacks[8];
static unsigned nr_callbacks;
static void attach(struct wl_client *c, struct wl_resource *r, struct wl_resource *b, int32_t x, int32_t y)
{
   seen.pending = b;
}
static void box(struct wl_client *c, struct wl_resource *r, int32_t x, int32_t y, int32_t w, int32_t h) {}
static void region(struct wl_client *c, struct wl_resource *r, struct wl_resource *g) {}
static void number(struct wl_client *c, struct wl_resource *r, int32_t n) {}
static void
frame(struct wl_client *c, struct wl_resource *r, uint32_t id)
{
   if (nr_callbacks == 8)
      abort();
   callbacks[nr_callbacks++] = wl_resource_create(c, &wl_callback_interface, 1, id);
}
static void
commit(struct wl_client *c, struct wl_resource *r)
{
   if (seen.pending) {
      if (seen.shown && seen.shown != seen.pending)
         wl_buffer_send_release(seen.shown);
      seen.shown = seen.pending;
      seen.pending = NULL;
      seen.commits++;
   }
   for (unsigned i = 0; i < nr_callbacks; i++) {
      wl_callback_send_done(callbacks[i], 0);
      wl_resource_destroy(callbacks[i]);
   }
   nr_callbacks = 0;
}
static const struct wl_surface_interface surface_impl = {destroy, attach, box, frame, region, region, commit, number,
                                                         number, box};
static void
new_surface(struct wl_client *c, struct wl_resource *r, uint32_t id)
{
   wl_resource_set_implementation(wl_resource_create(c, &wl_surface_interface, wl_resource_get_version(r), id),
                                  &surface_impl, NULL, NULL);
}
static const struct wl_region_interface region_impl = {destroy, box, box};
static void
new_region(struct wl_client *c, struct wl_resource *r, uint32_t id)
{
   wl_resource_set_implementation(wl_resource_create(c, &wl_region_interface, 1, id), &region_impl, NULL, NULL);
}
static const struct wl_compositor_interface compositor_impl = {new_surface, new_region};
static void
bind_compositor(struct wl_client *c, void *data, uint32_t version, uint32_t id)
{
   wl_resource_set_implementation(wl_resource_create(c, &wl_compositor_interface, version, id), &compositor_impl, NULL,
                                  NULL);
}

static void *
compositor(void *arg)
{
   struct wl_display *d = wl_display_create();
   wl_global_create(d, &wl_compositor_interface, 4, NULL, bind_compositor);
   wl_global_create(d, &zwp_linux_dmabuf_v1_interface, 4, NULL, bind_dmabuf);
   wl_client_create(d, (int)(intptr_t)arg);
   wl_display_run(d);
   return NULL;
}

/* ---- the application ---- */

static struct wl_compositor *app_compositor;
static void
global(void *data, struct wl_registry *r, uint32_t name, const char *interface, uint32_t version)
{
   if (!strcmp(interface, "wl_compositor"))
      app_compositor = wl_registry_bind(r, name, &wl_compositor_interface, 4);
}
static void global_remove(void *data, struct wl_registry *r, uint32_t name) {}
static const struct wl_registry_listener registry_listener = {global, global_remove};

static VkPhysicalDevice phys;
static VkDevice dev;

static VkDeviceMemory
memory_for(VkImage image, uint32_t types, const void *next)
{
   VkMemoryRequirements req;
   vkGetImageMemoryRequirements(dev, image, &req);
   types &= req.memoryTypeBits;
   if (!types) {
      printf("FAIL no memory type for the image\n");
      exit(1);
   }
   VkDeviceMemory mem;
   VK(vkAllocateMemory(dev, &(VkMemoryAllocateInfo){VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, next, req.size,
                                                    __builtin_ctz(types)}, NULL, &mem));
   VK(vkBindImageMemory(dev, image, mem, 0));
   return mem;
}

static void
dma_bufs(void)
{
   VkDrmFormatModifierPropertiesEXT mods[32];
   VkDrmFormatModifierPropertiesListEXT list = {VK_STRUCTURE_TYPE_DRM_FORMAT_MODIFIER_PROPERTIES_LIST_EXT, NULL, 32,
                                                mods};
   VkFormatProperties2 props = {VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2, &list};
   vkGetPhysicalDeviceFormatProperties2(phys, VK_FORMAT_B8G8R8A8_UNORM, &props);
   bool linear = false, afbc = false;
   for (uint32_t i = 0; i < list.drmFormatModifierCount; i++) {
      linear |= mods[i].drmFormatModifier == 0 &&
                mods[i].drmFormatModifierTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT;
      afbc |= mods[i].drmFormatModifier >> 56 == 8;
   }
   CHECK(linear, "LINEAR with storage among %u modifiers", list.drmFormatModifierCount);
   CHECK(afbc == !!getenv("EXPECT_AFBC"), "AFBC %soffered", afbc ? "" : "not ");

   const uint64_t want = 0;
   VkImageDrmFormatModifierListCreateInfoEXT ml = {
      VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_LIST_CREATE_INFO_EXT, NULL, 1, &want};
   VkExternalMemoryImageCreateInfo ext = {VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO, &ml,
                                          VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
   VkImageCreateInfo ci = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .pNext = &ext, .imageType = VK_IMAGE_TYPE_2D,
      .flags = VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT,
      .format = VK_FORMAT_B8G8R8A8_UNORM, .extent = {1280, 800, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = 1,
      .tiling = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT,
      .usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
   };
   VkImage image, again;
   VK(vkCreateImage(dev, &ci, NULL, &image));
   VkMemoryDedicatedAllocateInfo ded = {VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, NULL, image};
   VkExportMemoryAllocateInfo exp = {VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO, &ded,
                                     VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
   VkDeviceMemory mem = memory_for(image, ~0u, &exp);
   int fd = -1;
   PFN_vkGetMemoryFdKHR get_fd = (void *)vkGetDeviceProcAddr(dev, "vkGetMemoryFdKHR");
   PFN_vkGetMemoryFdPropertiesKHR fd_props = (void *)vkGetDeviceProcAddr(dev, "vkGetMemoryFdPropertiesKHR");
   VK(get_fd(dev, &(VkMemoryGetFdInfoKHR){VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR, NULL, mem,
                                          VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT}, &fd));
   VkSubresourceLayout layout;
   vkGetImageSubresourceLayout(dev, image, &(VkImageSubresource){VK_IMAGE_ASPECT_MEMORY_PLANE_0_BIT_EXT}, &layout);
   CHECK(fd >= 0 && layout.rowPitch >= 1280 * 4, "exported, row pitch %lu", (unsigned long)layout.rowPitch);

   VkMemoryFdPropertiesKHR fp = {VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR};
   VK(fd_props(dev, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, fd, &fp));
   VkMemoryRequirements req;
   vkGetImageMemoryRequirements(dev, image, &req);
   VkPhysicalDeviceMemoryProperties mp;
   vkGetPhysicalDeviceMemoryProperties(phys, &mp);
   bool local = false;
   for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
      local |= (fp.memoryTypeBits & req.memoryTypeBits) >> i & 1 &&
               mp.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
   CHECK(local, "a device-local type takes it (fd 0x%x, image 0x%x)", fp.memoryTypeBits, req.memoryTypeBits);
   VkMemoryFdPropertiesKHR none = {VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR};
   int pipes[2];
   if (pipe(pipes))
      exit(1);
   CHECK(fd_props(dev, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, pipes[0], &none) ==
            VK_ERROR_INVALID_EXTERNAL_HANDLE, "a pipe is no dma-buf");

   VkSubresourceLayout plane = {.rowPitch = layout.rowPitch};
   VkImageDrmFormatModifierExplicitCreateInfoEXT ex = {
      VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_EXPLICIT_CREATE_INFO_EXT, NULL, 0, 1, &plane};
   ext.pNext = &ex;
   ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT;
   VK(vkCreateImage(dev, &ci, NULL, &again));
   ded.image = again;
   VkImportMemoryFdInfoKHR imp = {VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR, &ded,
                                  VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, fd};
   VkDeviceMemory mem2 = memory_for(again, fp.memoryTypeBits, &imp);
   CHECK(mem2 != VK_NULL_HANDLE, "imported again");
   vkDestroyImage(dev, again, NULL);
   vkFreeMemory(dev, mem2, NULL);
   vkDestroyImage(dev, image, NULL);
   vkFreeMemory(dev, mem, NULL);
}

static void
swapchain(VkInstance instance, struct wl_display *display, struct wl_surface *wls, VkQueue queue, VkPresentModeKHR mode)
{
   VkSurfaceKHR surface;
   VkSwapchainKHR sc;
   VkBool32 supported = false;
   memset(&seen, 0, sizeof(seen));
   VK(vkCreateWaylandSurfaceKHR(instance, &(VkWaylandSurfaceCreateInfoKHR){
      VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR, NULL, 0, display, wls}, NULL, &surface));
   VK(vkGetPhysicalDeviceSurfaceSupportKHR(phys, 0, surface, &supported));
   CHECK(supported, "the queue presents to Wayland");
   VkSurfaceFormatKHR formats[32];
   uint32_t n = 32;
   vkGetPhysicalDeviceSurfaceFormatsKHR(phys, surface, &n, formats);
   bool bgra = false;
   for (uint32_t i = 0; i < n; i++)
      bgra |= formats[i].format == VK_FORMAT_B8G8R8A8_UNORM;
   CHECK(bgra, "B8G8R8A8 among %u surface formats", n);
   VK(vkCreateSwapchainKHR(dev, &(VkSwapchainCreateInfoKHR){
      .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR, .surface = surface, .minImageCount = 3,
      .imageFormat = VK_FORMAT_B8G8R8A8_UNORM, .imageExtent = {1280, 800}, .imageArrayLayers = 1,
      .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
      .preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR, .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
      .presentMode = mode}, NULL, &sc));
   VkImage images[16];
   n = 16;
   VK(vkGetSwapchainImagesKHR(dev, sc, &n, images));

   VkCommandPool pool;
   VkCommandBuffer cmd;
   VkSemaphore acquired, rendered[16];
   VkFence fence;
   VK(vkCreateCommandPool(dev, &(VkCommandPoolCreateInfo){VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL,
      VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT}, NULL, &pool));
   VK(vkAllocateCommandBuffers(dev, &(VkCommandBufferAllocateInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      NULL, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1}, &cmd));
   const VkSemaphoreCreateInfo si = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
   VK(vkCreateSemaphore(dev, &si, NULL, &acquired));
   for (uint32_t i = 0; i < n; i++)
      VK(vkCreateSemaphore(dev, &si, NULL, &rendered[i]));
   VK(vkCreateFence(dev, &(VkFenceCreateInfo){VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}, NULL, &fence));

   for (unsigned f = 0; f < FRAMES; f++) {
      uint32_t i;
      VK(vkAcquireNextImageKHR(dev, sc, 5000000000ull, acquired, VK_NULL_HANDLE, &i));
      VK(vkBeginCommandBuffer(cmd, &(VkCommandBufferBeginInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}));
      const VkImageSubresourceRange all = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      VkImageMemoryBarrier b = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                                .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .image = images[i],
                                .subresourceRange = all};
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1,
                           &b);
      vkCmdClearColorImage(cmd, images[i], b.newLayout, &(VkClearColorValue){{0, 0, 1, 1}}, 1, &all);
      b.oldLayout = b.newLayout;
      b.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, NULL, 0,
                           NULL, 1, &b);
      VK(vkEndCommandBuffer(cmd));
      const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
      VK(vkQueueSubmit(queue, 1, &(VkSubmitInfo){VK_STRUCTURE_TYPE_SUBMIT_INFO, NULL, 1, &acquired, &stage, 1, &cmd, 1,
                                                 &rendered[i]}, fence));
      /* Every other frame is long finished when it is presented: its semaphore has no sync file to give. */
      if (f & 1)
         VK(vkWaitForFences(dev, 1, &fence, true, 5000000000ull));
      VK(vkQueuePresentKHR(queue, &(VkPresentInfoKHR){VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, NULL, 1, &rendered[i], 1,
                                                      &sc, &i, NULL}));
      VK(vkWaitForFences(dev, 1, &fence, true, 5000000000ull));
      VK(vkResetFences(dev, 1, &fence));
   }
   VK(vkDeviceWaitIdle(dev));
   wl_display_roundtrip(display);
   CHECK(seen.commits == FRAMES, "mode %d: %u of %d frames reached the compositor", mode, seen.commits, FRAMES);
   CHECK(seen.dmabufs == n && !seen.bad, "%u dma-bufs for %u images, %u odd", seen.dmabufs, n, seen.bad);
   CHECK((seen.modifier >> 56 == 8) == !!getenv("EXPECT_AFBC"), "modifier 0x%lx", (unsigned long)seen.modifier);
   vkDestroySwapchainKHR(dev, sc, NULL);
   vkDestroySurfaceKHR(instance, surface, NULL);
}

int
main(void)
{
   int fds[2];
   pthread_t thread;
   setvbuf(stdout, NULL, _IOLBF, 0);
   if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, fds))
      return 1;
   pthread_create(&thread, NULL, compositor, (void *)(intptr_t)fds[0]);
   struct wl_display *display = wl_display_connect_to_fd(fds[1]);
   wl_registry_add_listener(wl_display_get_registry(display), &registry_listener, NULL);
   wl_display_roundtrip(display);
   struct wl_surface *wls = wl_compositor_create_surface(app_compositor);

   const char *inst_ext[] = {"VK_KHR_surface", "VK_KHR_wayland_surface"};
   VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3};
   VkInstance instance;
   VK(vkCreateInstance(&(VkInstanceCreateInfo){VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app,
      .enabledExtensionCount = 2, .ppEnabledExtensionNames = inst_ext}, NULL, &instance));
   uint32_t n = 1;
   VK(vkEnumeratePhysicalDevices(instance, &n, &phys));

   VkPhysicalDeviceDrmPropertiesEXT drm = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRM_PROPERTIES_EXT};
   VkPhysicalDeviceProperties2 props = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &drm};
   vkGetPhysicalDeviceProperties2(phys, &props);
   struct stat node;
   CHECK(!stat("/dev/mali0", &node) && drm.hasPrimary && drm.hasRender &&
         makedev(drm.primaryMajor, drm.primaryMinor) == node.st_rdev &&
         makedev(drm.renderMajor, drm.renderMinor) == node.st_rdev,
         "%s: primary %ld:%ld, render %ld:%ld", props.properties.deviceName, (long)drm.primaryMajor,
         (long)drm.primaryMinor, (long)drm.renderMajor, (long)drm.renderMinor);

   /* gamescope 3.16.29, CVulkanDevice::createDevice. */
   static const char *const need[] = {
      "VK_KHR_swapchain", "VK_KHR_swapchain_mutable_format", "VK_KHR_present_id", "VK_KHR_present_wait",
      "VK_EXT_image_drm_format_modifier", "VK_KHR_external_memory_fd", "VK_EXT_external_memory_dma_buf",
      "VK_KHR_external_semaphore_fd", "VK_EXT_queue_family_foreign", "VK_EXT_robustness2",
      "VK_EXT_physical_device_drm",
   };
   static VkExtensionProperties have[512];
   n = 512;
   vkEnumerateDeviceExtensionProperties(phys, NULL, &n, have);
   for (unsigned i = 0; i < sizeof(need) / sizeof(*need); i++) {
      bool found = false;
      for (uint32_t j = 0; j < n; j++)
         found |= !strcmp(have[j].extensionName, need[i]);
      if (!found)
         CHECK(false, "%s missing", need[i]);
   }

   const float prio = 1;
   VK(vkCreateDevice(phys, &(VkDeviceCreateInfo){
      .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1,
      .pQueueCreateInfos = &(VkDeviceQueueCreateInfo){VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1,
                                                      .pQueuePriorities = &prio},
      .enabledExtensionCount = sizeof(need) / sizeof(*need), .ppEnabledExtensionNames = need}, NULL, &dev));
   VkQueue queue;
   vkGetDeviceQueue(dev, 0, 0, &queue);

   dma_bufs();
   swapchain(instance, display, wls, queue, VK_PRESENT_MODE_FIFO_KHR);
   swapchain(instance, display, wls, queue, VK_PRESENT_MODE_MAILBOX_KHR);
   vkDestroyDevice(dev, NULL);
   vkDestroyInstance(instance, NULL);
   printf(failures ? "%d FAILED\n" : "all passed\n", failures);
   return failures != 0;
}
