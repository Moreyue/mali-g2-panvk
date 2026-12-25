/*
 * Copyright © 2024 Collabora Ltd.
 * Copyright © 2026 Arm Ltd.
 * SPDX-License-Identifier: MIT
 */

#include "panvk_cmd_buffer.h"
#include "panvk_entrypoints.h"
#include "panvk_event.h"
#include "panvk_instr.h"

#include "util/bitscan.h"
#if PAN_ARCH == 15
#include "panvk_g2_trace.h"
#include "util/u_debug.h"
#endif

#if PAN_ARCH == 15
/* PANVK_G2_EVENT_LAZY (debug.mesa.panvk.g2.event.lazy), default 5. Events touch nothing but their
 * own sync words. vkCmdSetEvent2 and vkCmdResetEvent2 first emit the waits barriers left deferred
 * only on the subqueues of their source scope: the word of such a subqueue is written after its
 * work, and a deferred wait can be part of the dependency chain that work starts. The other
 * subqueues write their word right away, and vkCmdWaitEvents2 only adds waits, so their deferred
 * waits stay deferred, and nothing of it counts as compute work that wrote memory
 * (PANVK_G2_VT_TRACK). 0: every subqueue emits its deferred waits first, as before.
 * Bit 1, unsafe, only the negative control of vulkan_vtdep VTDEP_EVENT=2: the source subqueues
 * keep theirs too.
 * Bit 2: a source subqueue keeps a deferred wait on another subqueue of the source scope. Whoever
 * waits for the event, the host included, waits for the words of all its source subqueues, and
 * that of the other one is only written after all its work so far, which is at least what the
 * deferred wait asks for. An event from everything to everything, in place of a wait for idle
 * (Eden sets ~70 per frame), then no longer makes every subqueue catch up with the others.
 * Bit 3, measuring only: vkCmdWaitEvents2 repeats the invalidation the fragment subqueue did when
 * it set the event. One subqueue does it for all and signals the others, which costs the
 * vertex/tiler subqueue all of its deferred waits, each time. */
DEBUG_GET_ONCE_NUM_OPTION(g2_event_lazy, "PANVK_G2_EVENT_LAZY", 5)

struct g2_event_scope {
   bool on, suppress;
};

static void
g2_event_begin(struct panvk_cmd_buffer *cmdbuf, uint32_t src_mask, const struct panvk_cs_deps *deps,
               struct g2_event_scope *s)
{
   const unsigned mode = debug_get_option_g2_event_lazy();
   const uint32_t iters = to_panvk_device(cmdbuf->vk.base.device)->csf.sb.all_iters_mask;
   uint32_t done = 0;

   panvk_per_arch(g2_cc_settle)(cmdbuf);
   s->on = mode != 0;
   if (!s->on)
      return;
   if (!(mode & 2)) {
      /* The subqueues whose word stands for all their work so far. */
      u_foreach_bit(i, (mode & 4) ? src_mask : 0) {
         if ((deps->src[i].wait_sb_mask & iters) == iters)
            done |= BITFIELD_BIT(i);
      }
      u_foreach_bit(i, src_mask) {
         const uint32_t open = i == PANVK_SUBQUEUE_VERTEX_TILER ? cmdbuf->state.g2_track.open : 0;

         if (done && !cmdbuf->state.g2_lazy.suppress &&
             !((cmdbuf->state.g2_lazy.mask[i] | open) & ~done))
            panvk_g2_rec_stat(PANVK_G2_REC_EV_KEPT);
         else
            (void)panvk_get_cs_builder(cmdbuf, i);
      }
   }
   panvk_per_arch(g2_track_own_compute_ex)(cmdbuf, true, false);
   s->suppress = cmdbuf->state.g2_lazy.suppress;
   cmdbuf->state.g2_lazy.suppress = true;
}

static void
g2_event_end(struct panvk_cmd_buffer *cmdbuf, struct g2_event_scope *s)
{
   if (!s->on)
      return;
   cmdbuf->state.g2_lazy.suppress = s->suppress;
   panvk_per_arch(g2_track_own_compute_ex)(cmdbuf, false, false);
   s->on = false;
}

/* PANVK_G2_EVENT_RESET (debug.mesa.panvk.g2.event.reset), default 1. Subqueues wait for the words
 * of one another. If each cleared its own when it comes to vkCmdResetEvent2, as with 0, another one
 * could still be on its way to that wait and never get past it. So they all come here first, with
 * what they have set themselves in place (the signals are deferred), one clears the words, and
 * nobody goes on to a later wait before that. The stages the application names do not count. */
DEBUG_GET_ONCE_NUM_OPTION(g2_event_reset, "PANVK_G2_EVENT_RESET", 1)

static void
g2_reset_event(struct panvk_cmd_buffer *cmdbuf, struct panvk_event *event)
{
   const uint32_t c = PANVK_SUBQUEUE_COMPUTE;
   struct panvk_cs_deps here = {0}, cleared = {0};
   struct g2_event_scope g2s;

   for (uint32_t i = 0; i < PANVK_SUBQUEUE_COUNT; i++) {
      here.src[i].wait_sb_mask =
         SB_MASK(LS) | SB_MASK(DEFERRED_FLUSH) | SB_MASK(DEFERRED_SYNC);
      if (i == c)
         continue;
      here.dst[c].wait_subqueue_mask |= BITFIELD_BIT(i);
      cleared.dst[i].wait_subqueue_mask = BITFIELD_BIT(c);
   }
   cleared.src[c].wait_sb_mask = SB_MASK(LS);

   panvk_per_arch(emit_barrier)(cmdbuf, here);
   g2_event_begin(cmdbuf, 0, &here, &g2s);
   struct cs_builder *b = panvk_get_cs_builder(cmdbuf, c);
   struct cs_index sync_addr = cs_scratch_reg64(b, 0);
   struct cs_index seqno = cs_scratch_reg32(b, 2);

   cs_move32_to(b, seqno, 0);
   for (uint32_t i = 0; i < PANVK_SUBQUEUE_COUNT; i++) {
      cs_move64_to(b, sync_addr,
                   panvk_priv_mem_dev_addr(event->syncobjs) + (i * sizeof(struct panvk_cs_sync32)));
      cs_sync32_set(b, false, MALI_CS_SYNC_SCOPE_CSG, seqno, sync_addr, cs_now());
   }
   g2_event_end(cmdbuf, &g2s);
   panvk_per_arch(emit_barrier)(cmdbuf, cleared);
}
#endif

VKAPI_ATTR void VKAPI_CALL
panvk_per_arch(CmdResetEvent2)(VkCommandBuffer commandBuffer, VkEvent _event,
                               VkPipelineStageFlags2 stageMask)
{
   VK_FROM_HANDLE(panvk_cmd_buffer, cmdbuf, commandBuffer);
#if PAN_ARCH == 15
   G2_CUNK_TAG(cmdbuf, 6);
   g2_merge_note(cmdbuf, PANVK_G2_MERGE_EVSET);
   g2_pm_break(cmdbuf, PANVK_G2_PM_CMD);
#endif
   VK_FROM_HANDLE(panvk_event, event, _event);

   /* Wrap stageMask with a VkDependencyInfo object so we can re-use
    * add_cs_deps(). */
   const VkMemoryBarrier2 barrier = {
      .srcStageMask = stageMask,
   };
   const VkDependencyInfo info = {
      .memoryBarrierCount = 1,
      .pMemoryBarriers = &barrier,
   };
   struct panvk_cs_deps deps = {0};

   panvk_per_arch(add_cs_deps)(cmdbuf, &info, &deps, false);

#if PAN_ARCH == 15
   const uint32_t g2_src = vk_stages_to_subqueue_mask(stageMask, SYNC_SCOPE_FIRST);
   struct g2_event_scope g2s;

   panvk_g2_rec_stat(PANVK_G2_REC_EV_SRC + g2_src);
   if (debug_get_option_g2_event_reset()) {
      g2_reset_event(cmdbuf, event);
      return;
   }
   g2_event_begin(cmdbuf, g2_src, &deps, &g2s);
#endif
   for (uint32_t i = 0; i < PANVK_SUBQUEUE_COUNT; i++) {
      struct cs_builder *b = panvk_get_cs_builder(cmdbuf, i);
      uint32_t sb_mask = deps.src[i].wait_sb_mask;
      struct cs_index sync_addr = cs_scratch_reg64(b, 0);
      struct cs_index seqno = cs_scratch_reg32(b, 2);
      struct cs_index cmp_scratch = cs_scratch_reg32(b, 3);

      cs_move64_to(b, sync_addr,
                   panvk_priv_mem_dev_addr(event->syncobjs) +
                      (i * sizeof(struct panvk_cs_sync32)));
      cs_load32_to(b, seqno, sync_addr,
                   offsetof(struct panvk_cs_sync32, seqno));

      cs_match(b, seqno, cmp_scratch) {
         cs_case(b, 0) {
            /* Nothing to do, we just need it defined for the default case. */
         }

         cs_default(b) {
            cs_move32_to(b, seqno, 0);
            cs_sync32_set(b, false, MALI_CS_SYNC_SCOPE_CSG, seqno, sync_addr,
                          cs_defer(sb_mask | SB_MASK(DEFERRED_FLUSH),
                                   SB_ID(DEFERRED_SYNC)));
         }
      }
   }
#if PAN_ARCH == 15
   g2_event_end(cmdbuf, &g2s);
#endif
}

static struct panvk_cache_flush_info
collect_event_cache_flush(const struct panvk_cs_deps *deps)
{
   struct panvk_cache_flush_info flush = {0};

   for (uint32_t i = 0; i < PANVK_SUBQUEUE_COUNT; i++) {
      flush.l2 |= deps->src[i].cache_flush.l2;
      flush.lsc |= deps->src[i].cache_flush.lsc;
      flush.others |= deps->src[i].cache_flush.others;
   }

   return flush;
}

static bool
panvk_event_transitions_execute_at_wait(const VkDependencyInfo *info)
{
   if (info->dependencyFlags & VK_DEPENDENCY_ASYMMETRIC_EVENT_BIT_KHR) {
      return true;
   }

   VkPipelineStageFlags2 src_stages =
      vk_collect_dependency_info_src_stages(info);

   return !(src_stages & ~VK_PIPELINE_STAGE_2_HOST_BIT);
}

VKAPI_ATTR void VKAPI_CALL
panvk_per_arch(CmdSetEvent2)(VkCommandBuffer commandBuffer, VkEvent _event,
                             const VkDependencyInfo *pDependencyInfo)
{
   VK_FROM_HANDLE(panvk_cmd_buffer, cmdbuf, commandBuffer);
#if PAN_ARCH == 15
   G2_CUNK_TAG(cmdbuf, 6);
   g2_merge_note(cmdbuf, PANVK_G2_MERGE_EVSET);
   g2_pm_break(cmdbuf, PANVK_G2_PM_CMD);
   panvk_per_arch(g2_oq_settle)(cmdbuf, false);
#endif
   VK_FROM_HANDLE(panvk_event, event, _event);
   struct panvk_cs_deps deps = {0};

#if PAN_ARCH == 15
   panvk_g2_trace("setevent src=%#x", vk_stages_to_subqueue_mask(
      vk_collect_dependency_info_src_stages(pDependencyInfo), SYNC_SCOPE_FIRST));
#endif
   panvk_per_arch(add_cs_deps)(cmdbuf, pDependencyInfo, &deps, true);

   /* vkCmdSetEvents() is not allowed to be called mid-render-pass */
   assert(!deps.needs_fb_barrier);

   STACK_ARRAY(uint64_t, crc_addrs, pDependencyInfo->imageMemoryBarrierCount);

   if (!crc_addrs) {
      vk_command_buffer_set_error(&cmdbuf->vk, VK_ERROR_OUT_OF_HOST_MEMORY);
      return;
   }

   if (!panvk_event_transitions_execute_at_wait(pDependencyInfo)) {
      panvk_per_arch(collect_crc_invalidation_deps)(pDependencyInfo, &deps,
                                                    crc_addrs);

      if (deps.crc.count) {
         uint32_t src_mask = vk_stages_to_subqueue_mask(
            vk_collect_dependency_info_src_stages(pDependencyInfo),
            SYNC_SCOPE_FIRST);

         /* Wait for the complete event source scope, invalidate CRC, then
          * release the source streams so their event signals happen after it.
          */
         struct panvk_cs_deps transition = {
            .crc = deps.crc,
         };

         transition.crc.src_subqueue_mask = src_mask;
         transition.crc.dst_subqueue_mask =
            src_mask ?: BITFIELD_BIT(PANVK_SUBQUEUE_COMPUTE);

         panvk_per_arch(emit_barrier)(cmdbuf, transition);
      }
   }

#if PAN_ARCH == 15
   const uint32_t g2_src = vk_stages_to_subqueue_mask(
      vk_collect_dependency_info_src_stages(pDependencyInfo), SYNC_SCOPE_FIRST);
   struct g2_event_scope g2s;

   panvk_g2_rec_stat(PANVK_G2_REC_EV_SRC + g2_src);
   g2_event_begin(cmdbuf, g2_src, &deps, &g2s);
#endif
   for (uint32_t i = 0; i < PANVK_SUBQUEUE_COUNT; i++) {
      struct cs_builder *b = panvk_get_cs_builder(cmdbuf, i);
      uint32_t sb_mask = deps.src[i].wait_sb_mask;
      struct cs_index sync_addr = cs_scratch_reg64(b, 0);
      struct cs_index seqno = cs_scratch_reg32(b, 2);
      struct cs_index cmp_scratch = cs_scratch_reg32(b, 3);

      cs_move64_to(b, sync_addr,
                   panvk_priv_mem_dev_addr(event->syncobjs) +
                      (i * sizeof(struct panvk_cs_sync32)));
      cs_load32_to(b, seqno, sync_addr,
                   offsetof(struct panvk_cs_sync32, seqno));

      cs_match(b, seqno, cmp_scratch) {
         cs_case(b, 0) {
            struct panvk_cache_flush_info cache_flush = deps.src[i].cache_flush;

            if (!panvk_cache_flush_is_nop(&cache_flush)) {
               /* We rely on r88 being zero since we're in the if (r88 == 0)
                * branch. */
               cs_flush_caches(b, cache_flush.l2, cache_flush.lsc,
                               cache_flush.others, seqno,
                               cs_defer(sb_mask, SB_ID(DEFERRED_FLUSH)));
            }

            cs_move32_to(b, seqno, 1);
            cs_sync32_set(b, false, MALI_CS_SYNC_SCOPE_CSG, seqno, sync_addr,
                          cs_defer(sb_mask | SB_MASK(DEFERRED_FLUSH),
                                   SB_ID(DEFERRED_SYNC)));
         }
      }
   }
#if PAN_ARCH == 15
   g2_event_end(cmdbuf, &g2s);
#endif
   STACK_ARRAY_FINISH(crc_addrs);
}

static void
cmd_wait_event(struct panvk_cmd_buffer *cmdbuf, struct panvk_event *event,
               const VkDependencyInfo *info)
{
   struct panvk_cs_deps deps = {0};

   panvk_per_arch(add_cs_deps)(cmdbuf, info, &deps, false);

   STACK_ARRAY(uint64_t, crc_addrs, info->imageMemoryBarrierCount);

   if (!crc_addrs) {
      vk_command_buffer_set_error(&cmdbuf->vk, VK_ERROR_OUT_OF_HOST_MEMORY);
      return;
   }

   if (panvk_event_transitions_execute_at_wait(info)) {
      panvk_per_arch(collect_crc_invalidation_deps)(info, &deps, crc_addrs);
   }

   struct panvk_cs_crc_deps crc = deps.crc;
#if PAN_ARCH == 15
   /* What the fragment subqueue invalidates on its own account it did before it wrote its word of
    * the event: the dependency was the same there. Only an asymmetric event is set without the
    * second scope. */
   if (!(info->dependencyFlags & VK_DEPENDENCY_ASYMMETRIC_EVENT_BIT_KHR) &&
       !(debug_get_option_g2_event_lazy() & 8))
      deps.src[PANVK_SUBQUEUE_FRAGMENT].cache_flush.others = deps.g2_frag_others;
#endif
   struct panvk_cache_flush_info cache_flush = collect_event_cache_flush(&deps);

   uint32_t dst_mask = vk_stages_to_subqueue_mask(
      vk_collect_dependency_info_dst_stages(info), SYNC_SCOPE_SECOND);

   bool has_wait_ops = crc.count || !panvk_cache_flush_is_nop(&cache_flush);

   uint32_t exec_mask = dst_mask;
   enum panvk_subqueue_id exec = panvk_crc_exec_subqueue(exec_mask);

   if (has_wait_ops) {
      uint32_t event_src_mask = 0;

      for (uint32_t i = 0; i < PANVK_SUBQUEUE_COUNT; i++)
         event_src_mask |= deps.dst[i].wait_subqueue_mask;

      deps.dst[exec].wait_subqueue_mask |= event_src_mask;
   }

#if PAN_ARCH == 15
   struct g2_event_scope g2s;

   panvk_g2_rec_stat(PANVK_G2_REC_EV_DST + dst_mask);
   g2_event_begin(cmdbuf, 0, &deps, &g2s);
#endif
   for (uint32_t i = 0; i < PANVK_SUBQUEUE_COUNT; i++) {
      struct cs_builder *b = panvk_get_cs_builder(cmdbuf, i);

      u_foreach_bit(j, deps.dst[i].wait_subqueue_mask) {
         struct cs_index sync_addr = cs_scratch_reg64(b, 0);
         struct cs_index seqno = cs_scratch_reg32(b, 2);

         cs_move64_to(b, sync_addr,
                      panvk_priv_mem_dev_addr(event->syncobjs) +
                         (j * sizeof(struct panvk_cs_sync32)));

         cs_move32_to(b, seqno, 0);
         panvk_instr_sync32_wait(cmdbuf, i, false, MALI_CS_CONDITION_GREATER,
                                 seqno, sync_addr);
      }
   }

#if PAN_ARCH == 15
   /* Invalidating CRC writes image memory: that is not the event's own. */
   if (crc.count)
      g2_event_end(cmdbuf, &g2s);
#endif
   if (has_wait_ops) {
      struct cs_builder *b = panvk_get_cs_builder(cmdbuf, exec);

      if (!panvk_cache_flush_is_nop(&cache_flush)) {
         struct cs_index flush_id = cs_scratch_reg32(b, 0);

         cs_move32_to(b, flush_id, 0);
         cs_flush_caches(b, cache_flush.l2, cache_flush.lsc, cache_flush.others,
                         flush_id, cs_defer(SB_IMM_MASK, SB_ID(IMM_FLUSH)));
         cs_wait_slot(b, SB_ID(IMM_FLUSH));
      }

      for (uint32_t i = 0; i < crc.count; i++)
         panvk_per_arch(cmd_invalidate_crc)(b, crc.addrs[i]);
#if PAN_ARCH == 15
      g2_event_end(cmdbuf, &g2s);
#endif

      uint32_t other_dst = dst_mask & ~BITFIELD_BIT(exec);

      if (other_dst) {
         struct panvk_cs_deps post = {0};

         post.src[exec].wait_sb_mask = SB_MASK(LS);

         u_foreach_bit(dst, other_dst)
            post.dst[dst].wait_subqueue_mask = BITFIELD_BIT(exec);

         panvk_per_arch(emit_barrier)(cmdbuf, post);
      }
   }
#if PAN_ARCH == 15
   g2_event_end(cmdbuf, &g2s);
#endif

   STACK_ARRAY_FINISH(crc_addrs);
}

VKAPI_ATTR void VKAPI_CALL
panvk_per_arch(CmdWaitEvents2)(VkCommandBuffer commandBuffer,
                               uint32_t eventCount, const VkEvent *pEvents,
                               const VkDependencyInfo *pDependencyInfos)
{
   VK_FROM_HANDLE(panvk_cmd_buffer, cmdbuf, commandBuffer);
#if PAN_ARCH == 15
   G2_CUNK_TAG(cmdbuf, 6);
   g2_merge_note(cmdbuf, PANVK_G2_MERGE_EVWAIT);
   g2_pm_break(cmdbuf, PANVK_G2_PM_CMD);
#endif

#if PAN_ARCH == 15
   if (!cmdbuf->state.g2_lazy.in_render) {
      /* The host may set the event once it has seen the results. */
      panvk_per_arch(g2_oq_settle)(cmdbuf, false);
      for (uint32_t i = 0; i < eventCount; i++)
         panvk_per_arch(g2_pending_clear_barrier)(cmdbuf, &pDependencyInfos[i]);
   }
#endif

   for (uint32_t i = 0; i < eventCount; i++) {
      VK_FROM_HANDLE(panvk_event, event, pEvents[i]);
      const VkDependencyInfo *info = &pDependencyInfos[i];
#if PAN_ARCH == 15
      panvk_g2_trace("waitevent src=%#llx dst=%#llx",
                     (unsigned long long)vk_collect_dependency_info_src_stages(info),
                     (unsigned long long)vk_collect_dependency_info_dst_stages(info));
#endif

#if PAN_ARCH == 15
      panvk_per_arch(g2_vt_relay)(cmdbuf, info);
#endif
      cmd_wait_event(cmdbuf, event, info);
   }
}
