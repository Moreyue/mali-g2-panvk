/* Colour targets that also have storage usage, as yuzu and what came from it create them: PANVK_G2_AFBC_STORAGE.
 *
 * usage: vulkan_afbcsto <driver.so> [seed]
 * Everything is done twice, to an image like that and to one created with VK_IMAGE_COMPRESSION_DISABLED_EXT, and what
 * is read back has to be the same: after render passes in the format of the image and in others of its size, by copies
 * and by shaders, before and after the first storage write. That comes from a compute shader outside render passes and
 * from a fragment shader inside one. As the emulator does, descriptors are written right before they are bound;
 * AFBCSTO_THREAD=1: descriptor sets by a thread that records nothing (its frame generation), which is waited for.
 * Prints one line for each format and way to bind descriptors, and AFBCSTO_RESULT bad=<n>.
 */
#define _POSIX_C_SOURCE 200809L
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "afbcsto_spv.h"

#define CHECK(call) do { VkResult r_ = (call); if (r_ != VK_SUCCESS) { \
   fprintf(stderr, "%s failed: %d\n", #call, r_); exit(1); } } while (0)
#define FUNCS(F) \
   F(vkGetDeviceQueue) F(vkCreateBuffer) F(vkGetBufferMemoryRequirements) F(vkAllocateMemory) F(vkBindBufferMemory) \
   F(vkMapMemory) F(vkCreateImage) F(vkGetImageMemoryRequirements) F(vkBindImageMemory) F(vkCreateImageView) \
   F(vkDestroyImage) F(vkDestroyImageView) F(vkFreeMemory) F(vkCreateRenderPass) F(vkCreateFramebuffer) F(vkCreateCommandPool) \
   F(vkAllocateCommandBuffers) F(vkBeginCommandBuffer) F(vkEndCommandBuffer) F(vkCmdPipelineBarrier) F(vkCmdBeginRenderPass) \
   F(vkCmdEndRenderPass) F(vkCmdCopyImageToBuffer) F(vkCmdCopyBufferToImage) F(vkCmdCopyImage) F(vkCmdBlitImage) \
   F(vkCmdClearColorImage) F(vkQueueSubmit) F(vkQueueWaitIdle) F(vkCreateShaderModule) F(vkCreatePipelineLayout) \
   F(vkCreateGraphicsPipelines) F(vkCreateComputePipelines) F(vkCreateDescriptorSetLayout) F(vkCreateDescriptorPool) \
   F(vkResetDescriptorPool) F(vkAllocateDescriptorSets) F(vkUpdateDescriptorSets) F(vkCreateSampler) F(vkCmdBindPipeline) \
   F(vkCmdBindDescriptorSets) F(vkCmdPushConstants) F(vkCmdDraw) F(vkCmdDispatch) F(vkCmdPushDescriptorSetKHR) \
   F(vkCreateDescriptorUpdateTemplate) F(vkUpdateDescriptorSetWithTemplate) F(vkCmdPushDescriptorSetWithTemplateKHR)
#define F(n) static PFN_##n n;
FUNCS(F)
#undef F

#define W 333
#define H 207
#define PIXELS (W * H)
#define READS 28            /* read back per image: each up to 16 bytes per pixel */
#define READ_BYTES (PIXELS * 16)

typedef struct { VkFormat format, plain, other; const char *name; } Format; /* plain: for storage; other: of the same size */
static const Format formats[] = {
   {VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_R32G32_UINT, "rgba16f"},
   {VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_R16G16B16A16_UINT, "rgba16f/ui"},
   {VK_FORMAT_B10G11R11_UFLOAT_PACK32, VK_FORMAT_B10G11R11_UFLOAT_PACK32, VK_FORMAT_R32_UINT, "r11g11b10f"},
   {VK_FORMAT_A8B8G8R8_UNORM_PACK32, VK_FORMAT_A8B8G8R8_UNORM_PACK32, VK_FORMAT_R32_UINT, "rgba8"},
   {VK_FORMAT_A8B8G8R8_SRGB_PACK32, VK_FORMAT_A8B8G8R8_UNORM_PACK32, VK_FORMAT_R16G16_UINT, "rgba8 srgb"},
   {VK_FORMAT_A2B10G10R10_UNORM_PACK32, VK_FORMAT_A2B10G10R10_UNORM_PACK32, VK_FORMAT_R32_UINT, "rgb10a2"},
   {VK_FORMAT_R8_UNORM, VK_FORMAT_R8_UNORM, VK_FORMAT_R8_UINT, "r8"},
   {VK_FORMAT_R8G8_UNORM, VK_FORMAT_R8G8_UNORM, VK_FORMAT_R16_UINT, "rg8"},
   {VK_FORMAT_R16_SFLOAT, VK_FORMAT_R16_SFLOAT, VK_FORMAT_R16_UINT, "r16f"},
   {VK_FORMAT_R16G16_SFLOAT, VK_FORMAT_R16G16_SFLOAT, VK_FORMAT_R32_UINT, "rg16f"},
   {VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32_UINT, "r32f"},
};
enum { BIND_POOL, BIND_TEMPLATE, BIND_PUSH, BIND_PUSH_TEMPLATE, BINDS };
static const char *bind_name[] = {"set", "set template", "push", "push template"};

static VkDevice device;
static VkQueue queue;
static VkPhysicalDeviceMemoryProperties mp;
static VkCommandBuffer cmd;
static VkSampler sampler;
static VkDescriptorPool pool;
/* 0: a storage image; 1: a texture and a buffer; 2: two storage images */
static VkDescriptorSetLayout set_layout[3], push_layout[3];
static VkPipelineLayout layout[3], layout_push[3];
static VkDescriptorUpdateTemplate tmpl[3], tmpl_push_cs[3], tmpl_push_gfx;
static VkShaderModule m_rect, m_draw, m_draw_u, m_draw_store, m_store, m_store2, m_read, m_read_u;
static VkBuffer back;
static uint8_t *map;
static int bind_way;
static uint32_t nreads, side;      /* what is being read back, for which of the two images */
static const char *read_name[READS];

typedef struct { int32_t rect[4], size[2]; uint32_t seed; } Push;
typedef struct { VkDescriptorImageInfo image, second; VkDescriptorBufferInfo buffer; } Data;
typedef struct { VkRenderPass clear, load; VkPipeline draw; } Pass; /* for one format */
typedef struct { VkImage image; VkDeviceMemory memory; VkImageView view, plain, other; VkFramebuffer fb, fb_other; VkFormat format; } Image;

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
static VkShaderModule
module(const uint32_t *code, size_t size)
{
   VkShaderModuleCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = size, .pCode = code};
   VkShaderModule m;
   CHECK(vkCreateShaderModule(device, &ci, NULL, &m));
   return m;
}
static VkRenderPass
render_pass(VkFormat format, VkAttachmentLoadOp load)
{
   VkAttachmentDescription att = {.format = format, .samples = VK_SAMPLE_COUNT_1_BIT, .loadOp = load,
      .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
      .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE, .initialLayout = VK_IMAGE_LAYOUT_GENERAL,
      .finalLayout = VK_IMAGE_LAYOUT_GENERAL};
   VkAttachmentReference ref = {0, VK_IMAGE_LAYOUT_GENERAL};
   VkSubpassDescription sub = {.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS, .colorAttachmentCount = 1, .pColorAttachments = &ref};
   VkRenderPassCreateInfo rpi = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, .attachmentCount = 1, .pAttachments = &att,
      .subpassCount = 1, .pSubpasses = &sub};
   VkRenderPass p;
   CHECK(vkCreateRenderPass(device, &rpi, NULL, &p));
   return p;
}
static VkPipeline
graphics(VkRenderPass rp, VkShaderModule fs, VkPipelineLayout pl)
{
   VkPipelineShaderStageCreateInfo st[2] = {
      {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = m_rect, .pName = "main"},
      {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = fs, .pName = "main"}};
   VkPipelineVertexInputStateCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
   VkPipelineInputAssemblyStateCreateInfo ia = {.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
      .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP};
   VkViewport v = {0, 0, W, H, 0, 1};
   VkRect2D s = {{0, 0}, {W, H}};
   VkPipelineViewportStateCreateInfo vp = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1,
      .pViewports = &v, .scissorCount = 1, .pScissors = &s};
   VkPipelineRasterizationStateCreateInfo rs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1};
   VkPipelineMultisampleStateCreateInfo ms = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
   VkPipelineColorBlendAttachmentState ba = {.colorWriteMask = 15};
   VkPipelineColorBlendStateCreateInfo cb = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1,
      .pAttachments = &ba};
   VkGraphicsPipelineCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .stageCount = 2, .pStages = st,
      .pVertexInputState = &vi, .pInputAssemblyState = &ia, .pViewportState = &vp, .pRasterizationState = &rs,
      .pMultisampleState = &ms, .pColorBlendState = &cb, .layout = pl, .renderPass = rp};
   VkPipeline p;
   CHECK(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &ci, NULL, &p));
   return p;
}
static VkPipeline
compute(VkShaderModule cs, VkPipelineLayout pl)
{
   VkComputePipelineCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
      .stage = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = cs, .pName = "main"},
      .layout = pl};
   VkPipeline p;
   CHECK(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &ci, NULL, &p));
   return p;
}
static VkImageView
view(VkImage image, VkFormat format, VkImageUsageFlags usage)
{
   VkImageViewUsageCreateInfo ui = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO, .usage = usage};
   VkImageViewCreateInfo vci = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .pNext = &ui, .image = image,
      .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = format, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
   VkImageView v;
   CHECK(vkCreateImageView(device, &vci, NULL, &v));
   return v;
}
static VkFramebuffer
framebuffer(VkRenderPass rp, VkImageView v)
{
   VkFramebufferCreateInfo fci = {.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = rp, .attachmentCount = 1,
      .pAttachments = &v, .width = W, .height = H, .layers = 1};
   VkFramebuffer f;
   CHECK(vkCreateFramebuffer(device, &fci, NULL, &f));
   return f;
}
static void
views(Image *i, const Format *f, VkRenderPass rp, VkRenderPass rp_other)
{
   const VkImageUsageFlags color = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
   i->view = view(i->image, f->format, color | (f->format == f->plain ? VK_IMAGE_USAGE_STORAGE_BIT : 0));
   i->plain = f->format == f->plain ? i->view : view(i->image, f->plain, color | VK_IMAGE_USAGE_STORAGE_BIT);
   i->other = view(i->image, f->other, color);
   i->fb = framebuffer(rp, i->view);
   i->fb_other = framebuffer(rp_other, i->other);
}
static Image
image(const Format *f, int plain, VkRenderPass rp, VkRenderPass rp_other)
{
   Image i = {.format = f->format};
   VkImageCompressionControlEXT cc = {.sType = VK_STRUCTURE_TYPE_IMAGE_COMPRESSION_CONTROL_EXT, .flags = VK_IMAGE_COMPRESSION_DISABLED_EXT};
   VkImageCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .pNext = plain ? &cc : NULL,
      .flags = VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT | VK_IMAGE_CREATE_EXTENDED_USAGE_BIT, .imageType = VK_IMAGE_TYPE_2D,
      .format = f->format, .extent = {W, H, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT,
      .tiling = VK_IMAGE_TILING_OPTIMAL, .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
      VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
   CHECK(vkCreateImage(device, &ici, NULL, &i.image));
   VkMemoryRequirements mr;
   vkGetImageMemoryRequirements(device, i.image, &mr);
   i.memory = memory(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, mr.size);
   CHECK(vkBindImageMemory(device, i.image, i.memory, 0));
   views(&i, f, rp, rp_other);
   return i;
}

/* ---- commands ---- */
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
to_general(VkImage image)
{
   VkImageMemoryBarrier ib = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT,
      .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
      .newLayout = VK_IMAGE_LAYOUT_GENERAL, .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = image, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
   vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &ib);
}
typedef struct { int which; VkDescriptorSet set; const VkWriteDescriptorSet *w; const Data *data; } SetWrite;
static void *
write_set(void *arg)
{
   const SetWrite *s = arg;
   if (bind_way == BIND_POOL) vkUpdateDescriptorSets(device, s->which ? 2 : 1, s->w, 0, NULL);
   else vkUpdateDescriptorSetWithTemplate(device, s->set, tmpl[s->which], s->data);
   return NULL;
}
static VkPipelineLayout
descriptors(int which, VkImageView v, VkImageView second, VkPipelineBindPoint point)
{
   const Data data = {{sampler, v, VK_IMAGE_LAYOUT_GENERAL}, {VK_NULL_HANDLE, second, VK_IMAGE_LAYOUT_GENERAL}, {back, 0, VK_WHOLE_SIZE}};
   VkWriteDescriptorSet w[2] = {
      {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstBinding = 0, .descriptorCount = 1,
       .descriptorType = which == 1 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, .pImageInfo = &data.image},
      {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstBinding = 1, .descriptorCount = 1,
       .descriptorType = which == 1 ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
       .pImageInfo = &data.second, .pBufferInfo = &data.buffer}};
   if (bind_way == BIND_PUSH) {
      vkCmdPushDescriptorSetKHR(cmd, point, layout_push[which], 0, which ? 2 : 1, w);
      return layout_push[which];
   }
   if (bind_way == BIND_PUSH_TEMPLATE) {
      vkCmdPushDescriptorSetWithTemplateKHR(cmd, point == VK_PIPELINE_BIND_POINT_GRAPHICS ? tmpl_push_gfx : tmpl_push_cs[which],
                                            layout_push[which], 0, &data);
      return layout_push[which];
   }
   VkDescriptorSetAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = pool,
      .descriptorSetCount = 1, .pSetLayouts = &set_layout[which]};
   VkDescriptorSet set;
   CHECK(vkAllocateDescriptorSets(device, &ai, &set));
   w[0].dstSet = w[1].dstSet = set;
   SetWrite sw = {which, set, w, &data};
   pthread_t thread;
   if (!getenv("AFBCSTO_THREAD") || pthread_create(&thread, NULL, write_set, &sw)) write_set(&sw);
   else pthread_join(thread, NULL);
   vkCmdBindDescriptorSets(cmd, point, layout[which], 0, 1, &set, 0, NULL);
   return layout[which];
}
static void
pass_begin(VkRenderPass rp, VkFramebuffer fb)
{
   const VkClearValue v = {.color.uint32 = {0, 0, 0, 0}};
   VkRenderPassBeginInfo rbi = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = rp, .framebuffer = fb,
      .renderArea = {{0, 0}, {W, H}}, .clearValueCount = 1, .pClearValues = &v};
   vkCmdBeginRenderPass(cmd, &rbi, VK_SUBPASS_CONTENTS_INLINE);
}
static void
draw(VkPipeline p, VkPipelineLayout pl, int x0, int y0, int x1, int y1, uint32_t seed)
{
   const Push c = {{x0, y0, x1, y1}, {W, H}, seed};
   vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
   vkCmdPushConstants(cmd, pl, VK_SHADER_STAGE_ALL, 0, sizeof(c), &c);
   vkCmdDraw(cmd, 4, 1, 0, 0);
}
static void
dispatch(VkPipeline p, VkPipelineLayout pl, uint32_t seed)
{
   const Push c = {{0}, {W, H}, seed};
   vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, p);
   vkCmdPushConstants(cmd, pl, VK_SHADER_STAGE_ALL, 0, sizeof(c), &c);
   vkCmdDispatch(cmd, (W + 7) / 8, (H + 7) / 8, 1);
}
static VkDeviceSize
read_at(const char *name)
{
   if (nreads == READS) { fprintf(stderr, "too many reads\n"); exit(1); }
   read_name[nreads] = name;
   return (VkDeviceSize)(side * READS + nreads++) * READ_BYTES;
}
static void
read_copy(const char *name, VkImage image, int x0, int y0, int x1, int y1)
{
   VkBufferImageCopy r = {.bufferOffset = read_at(name), .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
      .imageOffset = {x0, y0, 0}, .imageExtent = {x1 - x0, y1 - y0, 1}};
   all();
   vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_GENERAL, back, 1, &r);
   all();
}
static VkPipeline p_store[2], p_store2[2], p_read[2], p_read_u[2]; /* sets, push */
static void
read_shader(const char *name, VkImageView v, int is_uint)
{
   const int push = bind_way >= BIND_PUSH;
   const uint32_t at = read_at(name) / 16;
   all();
   dispatch(is_uint ? p_read_u[push] : p_read[push], descriptors(1, v, VK_NULL_HANDLE, VK_PIPELINE_BIND_POINT_COMPUTE), at);
   all();
}
static void
store(VkImageView v, uint32_t seed)
{
   all();
   dispatch(p_store[bind_way >= BIND_PUSH], descriptors(0, v, VK_NULL_HANDLE, VK_PIPELINE_BIND_POINT_COMPUTE), seed);
   all();
}

static void
store2(VkImageView a, VkImageView b, uint32_t seed)
{
   all();
   dispatch(p_store2[bind_way >= BIND_PUSH], descriptors(2, a, b, VK_PIPELINE_BIND_POINT_COMPUTE), seed);
   all();
}

/* ---- the test ---- */
#define IMAGES 8
static VkRenderPass rp8, rp8_clear;
static VkPipeline p8, p8_store[2];

static void
run(const Format *f, const Pass *own, const Pass *other, int plain, uint32_t seed)
{
   static const Format rgba8 = {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R32_UINT, ""};
   const int push = bind_way >= BIND_PUSH;
   Image i[IMAGES], b;

   side = plain;
   nreads = 0;
   for (int k = 0; k < IMAGES; k++) i[k] = image(f, plain, own->load, other->load);
   b = image(&rgba8, 1, rp8, rp8);

   begin();
   for (int k = 0; k < IMAGES; k++) to_general(i[k].image);
   to_general(b.image);

   /* New, with what was in the memory loaded: only what is drawn counts. */
   pass_begin(own->load, i[0].fb);
   draw(own->draw, layout[0], 40, 30, 200, 120, seed + 1);
   vkCmdEndRenderPass(cmd);
   read_copy("new, drawn to", i[0].image, 40, 30, 200, 120);

   /* Drawn to and read, also in a format of the same size. */
   all();
   pass_begin(own->clear, i[1].fb);
   draw(own->draw, layout[0], 0, 0, W, H, seed + 2);
   vkCmdEndRenderPass(cmd);
   read_copy("drawn, copy", i[1].image, 0, 0, W, H);
   read_shader("drawn, texture", i[1].view, 0);
   read_shader("drawn, other format", i[1].other, 1);
   pass_begin(other->load, i[1].fb_other);
   draw(other->draw, layout[0], 100, 20, 301, 177, seed + 3);
   vkCmdEndRenderPass(cmd);
   read_shader("drawn in the other format, texture", i[1].view, 0);
   read_copy("drawn in the other format, copy", i[1].image, 0, 0, W, H);

   /* Stored to by a compute shader: the rest has to stay. Then everything else again. */
   store(i[1].plain, seed + 4);
   read_copy("stored, copy", i[1].image, 0, 0, W, H);
   read_shader("stored, texture", i[1].view, 0);
   read_shader("stored, other format", i[1].other, 1);
   pass_begin(own->load, i[1].fb);
   draw(own->draw, layout[0], 7, 50, 150, 190, seed + 5);
   vkCmdEndRenderPass(cmd);
   read_shader("stored and drawn, texture", i[1].view, 0);
   store(i[1].plain, seed + 6);
   all();
   {
      /* to and from an image not stored to yet */
      VkImageCopy r = {.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
         .srcOffset = {16, 32, 0}, .dstOffset = {48, 16, 0}, .extent = {160, 128, 1}};
      pass_begin(own->clear, i[2].fb);
      draw(own->draw, layout[0], 0, 0, W, H, seed + 7);
      vkCmdEndRenderPass(cmd);
      all();
      vkCmdCopyImage(cmd, i[1].image, VK_IMAGE_LAYOUT_GENERAL, i[2].image, VK_IMAGE_LAYOUT_GENERAL, 1, &r);
      all();
      vkCmdCopyImage(cmd, i[2].image, VK_IMAGE_LAYOUT_GENERAL, i[1].image, VK_IMAGE_LAYOUT_GENERAL, 1, &r);
      read_shader("copied from, texture", i[1].view, 0);
      read_shader("copied to, texture", i[2].view, 0);
   }
   end();

   /* The next command buffer, with views made since. */
   begin();
   {
      Image n = i[1];
      views(&n, f, own->load, other->load);
      read_shader("new view, texture", n.view, 0);
      pass_begin(own->load, n.fb);
      draw(own->draw, layout[0], 200, 0, W, 90, seed + 8);
      vkCmdEndRenderPass(cmd);
      store(n.plain, seed + 9);
      read_copy("new view, drawn and stored", n.image, 0, 0, W, H);
   }

   /* Stored to by a fragment shader in a render pass, the second of two that can be merged, after a draw. */
   all();
   pass_begin(own->clear, i[3].fb);
   draw(own->draw, layout[0], 0, 0, W, H, seed + 10);
   vkCmdEndRenderPass(cmd);
   all();
   pass_begin(rp8_clear, b.fb);
   draw(p8, layout[0], 0, 0, W, H, seed + 11);
   vkCmdEndRenderPass(cmd);
   all();
   pass_begin(rp8, b.fb);
   draw(p8, layout[0], 20, 20, 120, 200, seed + 12);
   descriptors(0, i[3].plain, VK_NULL_HANDLE, VK_PIPELINE_BIND_POINT_GRAPHICS);
   draw(p8_store[push], push ? layout_push[0] : layout[0], 60, 10, 300, 150, seed + 13);
   draw(p8, layout[0], 250, 100, W, H, seed + 14);
   vkCmdEndRenderPass(cmd);
   read_copy("stored in a pass, copy", i[3].image, 0, 0, W, H);
   read_shader("stored in a pass, texture", i[3].view, 0);
   read_copy("target of that pass", b.image, 0, 0, W, H);

   /* Two at once, then between two passes to the same image. */
   for (int k = 6; k < 8; k++) {
      pass_begin(own->clear, i[k].fb);
      draw(own->draw, layout[0], 0, 0, W, H, seed + 20 + k);
      vkCmdEndRenderPass(cmd);
   }
   store2(i[6].plain, i[7].plain, seed + 19);
   read_shader("two stored, first, texture", i[6].view, 0);
   read_copy("two stored, first, copy", i[6].image, 0, 0, W, H);
   read_shader("two stored, second, texture", i[7].view, 0);
   read_copy("two stored, second, copy", i[7].image, 0, 0, W, H);
   all();
   pass_begin(own->clear, i[4].fb);
   draw(own->draw, layout[0], 0, 0, W, H, seed + 15);
   vkCmdEndRenderPass(cmd);
   store(i[4].plain, seed + 16);
   pass_begin(own->load, i[4].fb);
   draw(own->draw, layout[0], 90, 90, 180, 180, seed + 17);
   vkCmdEndRenderPass(cmd);
   read_shader("stored between passes, texture", i[4].view, 0);

   /* Filled by a clear and a copy from a buffer, never drawn to. */
   {
      const VkClearColorValue c = {.float32 = {0.25f, 0.5f, 0.75f, 1.0f}};
      const VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      VkImageBlit r = {.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .srcOffsets = {{0, 0, 0}, {W, H, 1}},
         .dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .dstOffsets = {{10, 10, 0}, {170, 110, 1}}};
      vkCmdClearColorImage(cmd, i[5].image, VK_IMAGE_LAYOUT_GENERAL, &c, 1, &range);
      all();
      vkCmdBlitImage(cmd, i[4].image, VK_IMAGE_LAYOUT_GENERAL, i[5].image, VK_IMAGE_LAYOUT_GENERAL, 1, &r, VK_FILTER_NEAREST);
      read_shader("cleared and blitted to, texture", i[5].view, 0);
      store(i[5].plain, seed + 18);
      vkCmdBlitImage(cmd, i[4].image, VK_IMAGE_LAYOUT_GENERAL, i[5].image, VK_IMAGE_LAYOUT_GENERAL, 1, &r, VK_FILTER_NEAREST);
      read_shader("stored and blitted to, texture", i[5].view, 0);
      vkCmdClearColorImage(cmd, i[5].image, VK_IMAGE_LAYOUT_GENERAL, &c, 1, &range);
      read_shader("stored and cleared, texture", i[5].view, 0);
   }
   end();
}

static void
layouts(void)
{
   for (int which = 0; which < 3; which++) {
      VkDescriptorSetLayoutBinding b[2] = {
         {0, which == 1 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_ALL, NULL},
         {1, which == 1 ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_ALL, NULL}};
      VkDescriptorUpdateTemplateEntry e[2] = {
         {0, 0, 1, b[0].descriptorType, offsetof(Data, image), 0}, {1, 0, 1, b[1].descriptorType, which == 1 ? offsetof(Data, buffer) : offsetof(Data, second), 0}};
      VkPushConstantRange pr = {VK_SHADER_STAGE_ALL, 0, sizeof(Push)};
      for (int push = 0; push < 2; push++) {
         VkDescriptorSetLayoutCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
            .flags = push ? VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR : 0, .bindingCount = which ? 2 : 1, .pBindings = b};
         VkDescriptorSetLayout *sl = push ? &push_layout[which] : &set_layout[which];
         VkPipelineLayout *pl = push ? &layout_push[which] : &layout[which];
         CHECK(vkCreateDescriptorSetLayout(device, &ci, NULL, sl));
         VkPipelineLayoutCreateInfo pi = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = sl,
            .pushConstantRangeCount = 1, .pPushConstantRanges = &pr};
         CHECK(vkCreatePipelineLayout(device, &pi, NULL, pl));
         VkDescriptorUpdateTemplateCreateInfo ti = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_UPDATE_TEMPLATE_CREATE_INFO,
            .descriptorUpdateEntryCount = which ? 2 : 1, .pDescriptorUpdateEntries = e,
            .templateType = push ? VK_DESCRIPTOR_UPDATE_TEMPLATE_TYPE_PUSH_DESCRIPTORS_KHR : VK_DESCRIPTOR_UPDATE_TEMPLATE_TYPE_DESCRIPTOR_SET,
            .descriptorSetLayout = *sl, .pipelineBindPoint = VK_PIPELINE_BIND_POINT_COMPUTE, .pipelineLayout = *pl, .set = 0};
         CHECK(vkCreateDescriptorUpdateTemplate(device, &ti, NULL, push ? &tmpl_push_cs[which] : &tmpl[which]));
         if (push && !which) {
            ti.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
            CHECK(vkCreateDescriptorUpdateTemplate(device, &ti, NULL, &tmpl_push_gfx));
         }
      }
   }
}

int
main(int argc, char **argv)
{
   void *library = argc > 1 ? dlopen(argv[1], RTLD_NOW | RTLD_LOCAL) : NULL;
   if (!library) { fprintf(stderr, "usage: %s driver.so [seed] (%s)\n", argv[0], argc > 1 ? dlerror() : ""); return 2; }
   const uint32_t seed = argc > 2 ? strtoul(argv[2], NULL, 0) : 1;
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
   VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "g2_afbcsto",
      .pEngineName = "yuzu Emulator", .apiVersion = VK_API_VERSION_1_1};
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
   const char *ext[] = {VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME};
   VkPhysicalDeviceFeatures feat = {.fragmentStoresAndAtomics = VK_TRUE, .shaderStorageImageWriteWithoutFormat = VK_TRUE};
   VkDeviceQueueCreateInfo qi = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &prio};
   VkDeviceCreateInfo di = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi,
      .enabledExtensionCount = 1, .ppEnabledExtensionNames = ext, .pEnabledFeatures = &feat};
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
   VkSamplerCreateInfo sci = {.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
   CHECK(vkCreateSampler(device, &sci, NULL, &sampler));
   VkDescriptorPoolSize ps[] = {{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 256}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 256},
      {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 256}};
   VkDescriptorPoolCreateInfo dpi = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 256, .poolSizeCount = 3, .pPoolSizes = ps};
   CHECK(vkCreateDescriptorPool(device, &dpi, NULL, &pool));

   VkBufferCreateInfo bci = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = (VkDeviceSize)READ_BYTES * READS * 2,
      .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT};
   CHECK(vkCreateBuffer(device, &bci, NULL, &back));
   VkMemoryRequirements mr;
   vkGetBufferMemoryRequirements(device, back, &mr);
   VkDeviceMemory bm = memory(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, mr.size);
   CHECK(vkBindBufferMemory(device, back, bm, 0));
   CHECK(vkMapMemory(device, bm, 0, VK_WHOLE_SIZE, 0, (void **)&map));

   layouts();
#define M(v, code) v = module(code, sizeof(code))
   M(m_rect, sp_rect); M(m_draw, sp_draw); M(m_draw_u, sp_draw_u); M(m_draw_store, sp_draw_store);
   M(m_store, sp_store); M(m_store2, sp_store2); M(m_read, sp_read); M(m_read_u, sp_read_u);
   for (int push = 0; push < 2; push++) {
      p_store[push] = compute(m_store, push ? layout_push[0] : layout[0]);
      p_store2[push] = compute(m_store2, push ? layout_push[2] : layout[2]);
      p_read[push] = compute(m_read, push ? layout_push[1] : layout[1]);
      p_read_u[push] = compute(m_read_u, push ? layout_push[1] : layout[1]);
   }
   rp8 = render_pass(VK_FORMAT_R8G8B8A8_UNORM, VK_ATTACHMENT_LOAD_OP_LOAD);
   rp8_clear = render_pass(VK_FORMAT_R8G8B8A8_UNORM, VK_ATTACHMENT_LOAD_OP_CLEAR);
   p8 = graphics(rp8, m_draw, layout[0]);
   for (int push = 0; push < 2; push++) p8_store[push] = graphics(rp8, m_draw_store, push ? layout_push[0] : layout[0]);

   uint32_t bad = 0;
   for (uint32_t k = 0; k < sizeof(formats) / sizeof(formats[0]); k++) {
      const Format *f = &formats[k];
      Pass own = {render_pass(f->format, VK_ATTACHMENT_LOAD_OP_CLEAR), render_pass(f->format, VK_ATTACHMENT_LOAD_OP_LOAD), 0};
      Pass other = {VK_NULL_HANDLE, render_pass(f->other, VK_ATTACHMENT_LOAD_OP_LOAD), 0};
      own.draw = graphics(own.load, m_draw, layout[0]);
      other.draw = graphics(other.load, m_draw_u, layout[0]);
      for (bind_way = 0; bind_way < BINDS; bind_way++) {
         uint32_t wrong = 0;
         memset(map, 0, bci.size);
         CHECK(vkResetDescriptorPool(device, pool, 0));
         run(f, &own, &other, 0, seed + k * 100);
         run(f, &own, &other, 1, seed + k * 100);
         for (uint32_t r = 0; r < nreads; r++) {
            const uint32_t *x = (const uint32_t *)(map + (size_t)r * READ_BYTES),
                           *y = (const uint32_t *)(map + (size_t)(READS + r) * READ_BYTES);
            uint32_t diff = 0, first = 0, used = 0;
            for (uint32_t w = READ_BYTES / 4; w-- > 0;) {
               if (x[w] != y[w]) { diff++; first = w; }
               used |= y[w];
            }
            if (!diff && used) continue;
            wrong++;
            printf("  %s, %s, %s: %u words differ, first %u: %08x, should be %08x\n", f->name, bind_name[bind_way], read_name[r],
                   diff, first, x[first], y[first]);
         }
         printf("%s, %s: %u of %u wrong\n", f->name, bind_name[bind_way], wrong, nreads);
         fflush(stdout);
         bad += wrong;
      }
   }
   printf("AFBCSTO_RESULT bad=%u\n", bad);
   return bad != 0;
}
