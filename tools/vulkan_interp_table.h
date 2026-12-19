/* The part of Mesa's device dispatch table that panvk_g2_interp.c calls, for vulkan_interp.c. */
#ifndef VULKAN_INTERP_TABLE_H
#define VULKAN_INTERP_TABLE_H

#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#define INTERP_FUNCTIONS(X) \
   X(CreateShaderModule) X(DestroyShaderModule) X(CreateDescriptorSetLayout) X(DestroyDescriptorSetLayout) \
   X(CreatePipelineLayout) X(DestroyPipelineLayout) X(CreateComputePipelines) X(CreateGraphicsPipelines) \
   X(DestroyPipeline) X(CreateImage) X(DestroyImage) X(GetImageMemoryRequirements2) X(AllocateMemory) X(FreeMemory) \
   X(BindImageMemory2) X(CreateImageView) X(DestroyImageView) X(CreateBuffer) X(DestroyBuffer) \
   X(GetBufferMemoryRequirements2) X(BindBufferMemory2) X(MapMemory) X(CreateSampler) X(DestroySampler) \
   X(CreateQueryPool) X(DestroyQueryPool) X(GetQueryPoolResults) X(CmdResetQueryPool) X(CmdWriteTimestamp2) \
   X(CmdPipelineBarrier2) X(CmdClearColorImage) X(CmdFillBuffer) X(CmdBindPipeline) X(CmdPushDescriptorSetKHR) \
   X(CmdPushConstants) X(CmdDispatch) X(CmdBeginRendering) X(CmdEndRendering) X(CmdSetViewport) X(CmdSetScissor) \
   X(CmdDraw)

struct vk_device_dispatch_table {
#define X(name) PFN_vk##name name;
   INTERP_FUNCTIONS(X)
#undef X
};

#endif
