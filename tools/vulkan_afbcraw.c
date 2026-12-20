/* Checks the AFBC layout assumptions behind a raw superblock copy (PANVK_G2_AFBC_RAWCOPY) on
 * RGBA16F images: 16x16 superblocks, headers in 4x4 superblock tiles, tiles row-major with a row
 * of tiles every row_stride bytes, the body after the headers at a 4096-byte boundary, sparse
 * payload slots of 2048 bytes in header order, payload offsets counted from the first header.
 *
 * The source is filled through vkCmdCopyBufferToImage (solid, smooth and noisy superblocks), the
 * destination is cleared, then the CPU copies superblocks from one mapping to the other (header
 * with the payload offset rebased, payload bytes as the header sizes say) and the GPU reads both
 * images back with vkCmdCopyImageToBuffer. Every texel of the copied region must match the
 * source and every other texel must still hold the clear colour.
 *
 * usage: vulkan_afbcraw driver.so src_w src_h dst_w dst_h copy_w copy_h [sx sy dx dy]
 *   offsets in pixels, multiples of 16. Prints AFBCRAW ... bad=<texels> and layout statistics.
 */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(call) do { VkResult r = (call); if (r != VK_SUCCESS) { \
   fprintf(stderr, "%s failed: %d\n", #call, r); return 1; } } while (0)
#define LOAD(name) PFN_##name name = (PFN_##name)get(instance, #name); \
   if (!name) { fprintf(stderr, "%s missing\n", #name); return 1; }

static uint32_t
memory_type(const VkPhysicalDeviceMemoryProperties *mp, uint32_t bits, VkMemoryPropertyFlags flags)
{
   for (uint32_t i = 0; i < mp->memoryTypeCount; i++)
      if ((bits & (1u << i)) && (mp->memoryTypes[i].propertyFlags & flags) == flags)
         return i;
   return UINT32_MAX;
}

struct layout {
   uint32_t w, h, sbw, sbh, row_stride, header_size, body;
};

static struct layout
afbc_layout(uint32_t w, uint32_t h)
{
   struct layout l = {.w = w, .h = h};
   uint32_t aw = (w + 63) & ~63u, ah = (h + 63) & ~63u;
   l.sbw = aw / 16;
   l.sbh = ah / 16;
   l.row_stride = l.sbw * 4 * 16;
   l.header_size = l.row_stride * (ah / 64);
   l.body = (l.header_size + 4095) & ~4095u;
   return l;
}

/* Byte offset of the header of superblock (x, y). */
static uint32_t
header_offset(const struct layout *l, uint32_t x, uint32_t y)
{
   /* Inside a tile the headers go in Morton order: x0, y0, x1, y1. */
   uint32_t m = (x & 1) | (y & 1) << 1 | (x & 2) << 1 | (y & 2) << 2;
   return (y / 4) * l->row_stride + (x / 4) * 256 + m * 16;
}

static uint32_t
subblock_size(const uint64_t *hdr, unsigned i)
{
   unsigned bit = 32 + i * 6;
   uint64_t v = bit + 6 <= 64 ? hdr[0] >> bit :
                bit >= 64 ? hdr[1] >> (bit - 64) : (hdr[0] >> bit) | (hdr[1] << (64 - bit));
   return v & 63;
}

static uint32_t
payload_size(const uint64_t *hdr)
{
   if (subblock_size(hdr, 0) == 0)
      return 0;
   uint32_t size = 0;
   for (unsigned i = 0; i < 16; i++) {
      /* 64-bit texels: sizes in units of two bytes, 1 means uncompressed (4x4x8 bytes). */
      uint32_t s = subblock_size(hdr, i);
      size += s == 1 ? 128 : s * 2;
   }
   return (size + 15) & ~15u;
}

int
main(int argc, char **argv)
{
   setbuf(stdout, NULL);
   if (argc < 8) {
      fprintf(stderr, "usage: %s driver src_w src_h dst_w dst_h copy_w copy_h [sx sy dx dy]\n", argv[0]);
      return 2;
   }
   uint32_t sw = atoi(argv[2]), sh = atoi(argv[3]), dw = atoi(argv[4]), dh = atoi(argv[5]);
   uint32_t cw = atoi(argv[6]), ch = atoi(argv[7]);
   uint32_t sx = argc > 11 ? atoi(argv[8]) : 0, sy = argc > 11 ? atoi(argv[9]) : 0;
   uint32_t dx = argc > 11 ? atoi(argv[10]) : 0, dy = argc > 11 ? atoi(argv[11]) : 0;
   if ((sx | sy | dx | dy) % 16 || sx + cw > sw || sy + ch > sh || dx + cw > dw || dy + ch > dh)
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
      .pApplicationName = "g2_afbcraw", .apiVersion = VK_API_VERSION_1_1};
   VkInstanceCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
      .pApplicationInfo = &app};
   VkInstance instance;
   CHECK(create(&ici, NULL, &instance));
   LOAD(vkEnumeratePhysicalDevices); LOAD(vkGetPhysicalDeviceMemoryProperties);
   LOAD(vkGetPhysicalDeviceQueueFamilyProperties);
   LOAD(vkCreateDevice); LOAD(vkGetDeviceQueue); LOAD(vkCreateBuffer);
   LOAD(vkGetBufferMemoryRequirements); LOAD(vkAllocateMemory); LOAD(vkBindBufferMemory);
   LOAD(vkMapMemory); LOAD(vkCreateImage); LOAD(vkGetImageMemoryRequirements);
   LOAD(vkBindImageMemory); LOAD(vkCreateCommandPool); LOAD(vkAllocateCommandBuffers);
   LOAD(vkBeginCommandBuffer); LOAD(vkEndCommandBuffer); LOAD(vkResetCommandBuffer);
   LOAD(vkCmdPipelineBarrier); LOAD(vkCmdCopyBufferToImage); LOAD(vkCmdCopyImageToBuffer);
   LOAD(vkCmdClearColorImage); LOAD(vkQueueSubmit); LOAD(vkQueueWaitIdle);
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
   const VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                      VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

   /* The images of the copies Lost Odyssey Recomp makes: render target, sampled, copied. */
   VkImage images[2];
   uint8_t *maps[2];
   VkDeviceSize sizes[2];
   uint32_t ext[2][2] = {{sw, sh}, {dw, dh}};
   for (unsigned i = 0; i < 2; i++) {
      VkImageCreateInfo ii = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
         .imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_R16G16B16A16_SFLOAT,
         .extent = {ext[i][0], ext[i][1], 1}, .mipLevels = 1, .arrayLayers = 1,
         .samples = VK_SAMPLE_COUNT_1_BIT, .tiling = VK_IMAGE_TILING_OPTIMAL,
         .usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                  VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
         .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED};
      CHECK(vkCreateImage(device, &ii, NULL, &images[i]));
      VkMemoryRequirements req;
      vkGetImageMemoryRequirements(device, images[i], &req);
      uint32_t type = memory_type(&mp, req.memoryTypeBits, host);
      if (type == UINT32_MAX) { fprintf(stderr, "no host-visible memory for the image\n"); return 1; }
      VkMemoryAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
         .allocationSize = req.size, .memoryTypeIndex = type};
      VkDeviceMemory mem;
      CHECK(vkAllocateMemory(device, &ai, NULL, &mem));
      CHECK(vkBindImageMemory(device, images[i], mem, 0));
      CHECK(vkMapMemory(device, mem, 0, req.size, 0, (void **)&maps[i]));
      sizes[i] = req.size;
   }
   struct layout ls = afbc_layout(sw, sh), ld = afbc_layout(dw, dh);
   printf("layout src %ux%u size %llu header %u body %u + %u | dst %ux%u size %llu header %u body %u + %u\n",
          sw, sh, (unsigned long long)sizes[0], ls.header_size, ls.body, ls.sbw * ls.sbh * 2048,
          dw, dh, (unsigned long long)sizes[1], ld.header_size, ld.body, ld.sbw * ld.sbh * 2048);
   if (ls.body + ls.sbw * ls.sbh * 2048 > sizes[0] || ld.body + ld.sbw * ld.sbh * 2048 > sizes[1]) {
      printf("AFBCRAW layout larger than the allocation, not AFBC as assumed\n");
      return 1;
   }

   /* Upload and readback buffers. */
   VkDeviceSize up_size = (VkDeviceSize)sw * sh * 8, rb_size = up_size + (VkDeviceSize)dw * dh * 8;
   VkBuffer bufs[2];
   uint16_t *bmaps[2];
   VkDeviceSize bsz[2] = {up_size, rb_size};
   for (unsigned i = 0; i < 2; i++) {
      VkBufferCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = bsz[i],
         .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT};
      CHECK(vkCreateBuffer(device, &bi, NULL, &bufs[i]));
      VkMemoryRequirements req;
      vkGetBufferMemoryRequirements(device, bufs[i], &req);
      VkMemoryAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
         .allocationSize = req.size, .memoryTypeIndex = memory_type(&mp, req.memoryTypeBits, host)};
      VkDeviceMemory mem;
      CHECK(vkAllocateMemory(device, &ai, NULL, &mem));
      CHECK(vkBindBufferMemory(device, bufs[i], mem, 0));
      CHECK(vkMapMemory(device, mem, 0, bsz[i], 0, (void **)&bmaps[i]));
   }
   /* Solid, smooth and noisy superblocks, so all three payload kinds show up. */
   uint32_t seed = 777;
   for (uint32_t y = 0; y < sh; y++)
      for (uint32_t x = 0; x < sw; x++)
         for (uint32_t c = 0; c < 4; c++) {
            uint32_t kind = (x / 16 + y / 16 * 3) % 3;
            seed = seed * 1103515245u + 12345u;
            uint16_t v = kind == 0 ? (uint16_t)(0x3000 + ((x / 16 * 7 + y / 16 * 13 + c) & 0x3ff)) :
                         kind == 1 ? (uint16_t)(0x3800 | ((x + y * 2 + c * 64) & 0x3ff)) :
                                     (uint16_t)(0x3400 | ((seed >> 16) & 0x7ff));
            /* Every bit random in some noisy superblocks, so some subblocks stay uncompressed. */
            if (kind == 2 && (x / 16 + y / 16) % 4 == 0)
               v = (uint16_t)(seed >> 8);
            bmaps[0][((size_t)y * sw + x) * 4 + c] = v;
         }

   VkCommandPoolCreateInfo pci = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, .queueFamilyIndex = family};
   VkCommandPool pool;
   CHECK(vkCreateCommandPool(device, &pci, NULL, &pool));
   VkCommandBufferAllocateInfo cai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool = pool, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1};
   VkCommandBuffer cmd;
   CHECK(vkAllocateCommandBuffers(device, &cai, &cmd));
   VkCommandBufferBeginInfo cbi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
   VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1,
      .pCommandBuffers = &cmd};
   VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
   VkImageMemoryBarrier b[2];
   for (unsigned i = 0; i < 2; i++)
      b[i] = (VkImageMemoryBarrier){.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
         .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
         .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
         .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
         .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = images[i],
         .subresourceRange = range};

   /* 1: fill the source, clear the destination. */
   CHECK(vkBeginCommandBuffer(cmd, &cbi));
   vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                        0, 0, NULL, 0, NULL, 2, b);
   VkBufferImageCopy bic = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
      .imageExtent = {sw, sh, 1}};
   vkCmdCopyBufferToImage(cmd, bufs[0], images[0], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bic);
   VkClearColorValue clear = {.float32 = {0.125f, 0.25f, 0.5f, 1.0f}};
   vkCmdClearColorImage(cmd, images[1], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clear, 1, &range);
   /* Rewrite part of the destination with real data too, so it has payloads of its own. */
   VkBufferImageCopy part = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
      .imageOffset = {0, 0, 0}, .imageExtent = {dw < sw ? dw : sw, 16 < dh ? 16 : dh, 1},
      .bufferRowLength = sw};
   vkCmdCopyBufferToImage(cmd, bufs[0], images[1], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &part);
   VkMemoryBarrier host_rd = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
      .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
      .dstAccessMask = VK_ACCESS_HOST_READ_BIT | VK_ACCESS_HOST_WRITE_BIT};
   vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                        0, 1, &host_rd, 0, NULL, 0, NULL);
   CHECK(vkEndCommandBuffer(cmd));
   CHECK(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
   CHECK(vkQueueWaitIdle(queue));

   /* Layout statistics of the source. */
   unsigned solid = 0, canon = 0, other = 0, unc = 0, total_payload = 0;
   for (uint32_t y = 0; y < (sh + 15) / 16; y++)
      for (uint32_t x = 0; x < (sw + 15) / 16; x++) {
         const uint64_t *h = (const uint64_t *)(maps[0] + header_offset(&ls, x, y));
         uint32_t p = payload_size(h);
         uint32_t slot = ls.body + header_offset(&ls, x, y) / 16 * 2048;
         if (!p) { solid++; continue; }
         total_payload += p;
         for (unsigned i = 0; i < 16; i++) unc += subblock_size(h, i) == 1;
         if ((uint32_t)h[0] == slot) canon++;
         else {
            if (other < 4)
               printf("non-canonical header (%u,%u): offset %u slot %u words %016llx %016llx\n", x, y,
                      (uint32_t)h[0], slot, (unsigned long long)h[0], (unsigned long long)h[1]);
            other++;
         }
      }
   printf("src superblocks: solid %u canonical %u other %u, uncompressed subblocks %u, payload %u bytes\n",
          solid, canon, other, unc, total_payload);

   /* 2: the raw copy on the CPU. */
   for (uint32_t y = 0; y < (ch + 15) / 16; y++)
      for (uint32_t x = 0; x < (cw + 15) / 16; x++) {
         uint32_t so = header_offset(&ls, sx / 16 + x, sy / 16 + y);
         uint32_t dof = header_offset(&ld, dx / 16 + x, dy / 16 + y);
         uint64_t h[2];
         memcpy(h, maps[0] + so, 16);
         uint32_t p = payload_size(h);
         if (p && getenv("AFBCRAW_FULL"))
            p = 2048;
         if (p && getenv("AFBCRAW_SCALE"))
            p = p * atoi(getenv("AFBCRAW_SCALE")) > 2048 ? 2048 : p * atoi(getenv("AFBCRAW_SCALE"));
         if (getenv("AFBCRAW_DUMP") && x == (uint32_t)atoi(getenv("AFBCRAW_DUMP")) && y < 4) {
            const uint64_t *d = (const uint64_t *)(maps[1] + dof);
            printf("sb (%u,%u) src %016llx %016llx dst-before %016llx %016llx size %u\n", x, y,
                   (unsigned long long)h[0], (unsigned long long)h[1], (unsigned long long)d[0],
                   (unsigned long long)d[1], p);
         }
         if (p) {
            uint32_t slot = ld.body + dof / 16 * 2048;
            memcpy(maps[1] + slot, maps[0] + (uint32_t)h[0], p);
            h[0] = (h[0] & ~0xffffffffull) | slot;
         }
         memcpy(maps[1] + dof, h, 16);
      }

   /* 3: read both images back. */
   CHECK(vkResetCommandBuffer(cmd, 0));
   CHECK(vkBeginCommandBuffer(cmd, &cbi));
   VkMemoryBarrier host_wr = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
      .srcAccessMask = VK_ACCESS_HOST_WRITE_BIT, .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT};
   for (unsigned i = 0; i < 2; i++) {
      b[i].srcAccessMask = VK_ACCESS_HOST_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
      b[i].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
      b[i].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
      b[i].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
   }
   vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_HOST_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &host_wr, 0, NULL, 2, b);
   VkBufferImageCopy rb0 = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
      .imageExtent = {sw, sh, 1}};
   VkBufferImageCopy rb1 = {.bufferOffset = up_size,
      .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {dw, dh, 1}};
   vkCmdCopyImageToBuffer(cmd, images[0], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, bufs[1], 1, &rb0);
   vkCmdCopyImageToBuffer(cmd, images[1], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, bufs[1], 1, &rb1);
   VkMemoryBarrier to_host = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
      .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
   vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1,
                        &to_host, 0, NULL, 0, NULL);
   CHECK(vkEndCommandBuffer(cmd));
   CHECK(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
   CHECK(vkQueueWaitIdle(queue));

   const uint16_t *rs = bmaps[1], *rd = bmaps[1] + up_size / 2;
   unsigned src_bad = 0, in_bad = 0, out_bad = 0, kind_bad[3] = {0}, shown = 0;
   for (size_t i = 0; i < (size_t)sw * sh * 4; i++)
      src_bad += rs[i] != bmaps[0][i];
   /* Outside the copy: the clear colour, or the source rows written into the first 16 rows. */
   const uint16_t cc[4] = {0x3000, 0x3400, 0x3800, 0x3c00};
   for (uint32_t y = 0; y < dh; y++)
      for (uint32_t x = 0; x < dw; x++)
         for (uint32_t c = 0; c < 4; c++) {
            uint16_t v = rd[((size_t)y * dw + x) * 4 + c];
            if (x >= dx && x < dx + cw && y >= dy && y < dy + ch) {
               unsigned bad = v != rs[((size_t)(y - dy + sy) * sw + (x - dx + sx)) * 4 + c];
               in_bad += bad;
               kind_bad[((x - dx + sx) / 16 + (y - dy + sy) / 16 * 3) % 3] += bad;
               if (bad && shown < 6 && c == 0) {
                  shown++;
                  printf("bad (%u,%u) got %04x %04x %04x %04x want %04x %04x %04x %04x\n", x, y,
                         rd[((size_t)y * dw + x) * 4], rd[((size_t)y * dw + x) * 4 + 1],
                         rd[((size_t)y * dw + x) * 4 + 2], rd[((size_t)y * dw + x) * 4 + 3],
                         rs[((size_t)(y - dy + sy) * sw + (x - dx + sx)) * 4],
                         rs[((size_t)(y - dy + sy) * sw + (x - dx + sx)) * 4 + 1],
                         rs[((size_t)(y - dy + sy) * sw + (x - dx + sx)) * 4 + 2],
                         rs[((size_t)(y - dy + sy) * sw + (x - dx + sx)) * 4 + 3]);
               }
            }
            else if (y < 16 && x < sw)
               out_bad += v != rs[((size_t)y * sw + x) * 4 + c];
            else
               out_bad += v != cc[c];
         }
   printf("AFBCRAW src=%ux%u dst=%ux%u copy=%ux%u+%u+%u->%u+%u src_readback_bad=%u copy_bad=%u outside_bad=%u\n",
          sw, sh, dw, dh, cw, ch, sx, sy, dx, dy, src_bad, in_bad, out_bad);
   printf("bad by superblock kind: solid %u smooth %u noise %u\n", kind_bad[0], kind_bad[1], kind_bad[2]);
   vkDestroyDevice(device, NULL);
   vkDestroyInstance(instance, NULL);
   return src_bad || in_bad || out_bad;
}
