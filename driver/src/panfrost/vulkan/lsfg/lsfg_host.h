// SPDX-License-Identifier: GPL-3.0-or-later
// (part of this folder: LICENSE.md)

// panvk's stand-ins for what lsfg_chain.c took from Swap2-Native's replay (its vka.h): the device's functions (vk.*),
// the device and the queue (V.*), a memory type finder, an image layout barrier and the log. The functions are the
// driver's own, filled in from the device's dispatch table by panvk_g2_lsfg.c before a chain is made.
#pragma once
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <vulkan/vulkan.h>

#include "util/log.h"

#define VKA_DECL(f) PFN_##f f;
#define LSFG_VK_FNS(X)                                                                                                    \
    X(vkAllocateCommandBuffers) X(vkAllocateDescriptorSets) X(vkAllocateMemory) X(vkBeginCommandBuffer)                   \
    X(vkBindBufferMemory) X(vkBindImageMemory) X(vkCmdBindDescriptorSets) X(vkCmdBindPipeline) X(vkCmdDispatch)           \
    X(vkCmdPipelineBarrier) X(vkCreateBuffer) X(vkCreateCommandPool) X(vkCreateComputePipelines)                          \
    X(vkCreateDescriptorPool) X(vkCreateDescriptorSetLayout) X(vkCreateImage) X(vkCreateImageView)                         \
    X(vkCreatePipelineLayout) X(vkCreateSampler) X(vkCreateShaderModule) X(vkDestroyBuffer) X(vkDestroyImage)             \
    X(vkDestroyImageView) X(vkDestroySampler) X(vkDestroyShaderModule) X(vkEndCommandBuffer) X(vkFreeMemory)              \
    X(vkGetBufferMemoryRequirements) X(vkGetDeviceProcAddr) X(vkGetImageMemoryRequirements) X(vkMapMemory)                 \
    X(vkQueueSubmit) X(vkQueueWaitIdle) X(vkUpdateDescriptorSets) X(vkCmdClearColorImage)
typedef struct { LSFG_VK_FNS(VKA_DECL) } lsfg_vk_table;
extern lsfg_vk_table lsfg_vk_fns;
#define vk lsfg_vk_fns

typedef struct {
    VkDevice dev; VkQueue q; uint32_t qf; VkDeviceSize ub_align; pthread_mutex_t qmu;
    bool null_desc; VkPhysicalDeviceMemoryProperties mem;
} lsfg_v;
extern lsfg_v lsfg_v_dev;
#define V lsfg_v_dev

#define VLOG(...) mesa_logi("panvk " __VA_ARGS__)
#define VRED(...) mesa_logw("panvk " __VA_ARGS__)

// A memory type of `bits` with all of `want` and none of `avoid` (UINT32_MAX: none)
static inline uint32_t vka_mem_type(uint32_t bits, VkMemoryPropertyFlags want, VkMemoryPropertyFlags avoid) {
    for (uint32_t i = 0; i < V.mem.memoryTypeCount; i++) {
        VkMemoryPropertyFlags f = V.mem.memoryTypes[i].propertyFlags;
        if ((bits & (1u << i)) && (f & want) == want && !(f & avoid)) return i;
    }
    return UINT32_MAX;
}

static inline void vka_img_barrier(VkCommandBuffer cb, VkImage img, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier b = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                              .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT,
                              .oldLayout = from, .newLayout = to, .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                              .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = img, .subresourceRange = {aspect, 0, 1, 0, 1}};
    vk.vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &b);
}

// The pipelines are compiled on the application's thread, whose floating point mode (FPCR) may not be the default
// one: default around the compiles
static inline uint64_t vk_fp_host(const char *why) {
    (void)why;
#if defined(__aarch64__)
    uint64_t f;
    __asm__ volatile("mrs %0, fpcr" : "=r"(f));
    __asm__ volatile("msr fpcr, %0" : : "r"((uint64_t)0));
    return f;
#else
    return 0;
#endif
}
static inline void vk_fp_put(uint64_t f) {
#if defined(__aarch64__)
    __asm__ volatile("msr fpcr, %0" : : "r"(f));
#else
    (void)f;
#endif
}
