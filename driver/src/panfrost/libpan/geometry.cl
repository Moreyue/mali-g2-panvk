/*
 * Copyright 2026 Collabora Ltd.
 * SPDX-License-Identifier: MIT
 */

#include "poly/cl/restart.h"
#include "poly/geometry.h"

#if PAN_ARCH >= 10
/* Whether size more bytes fit. poly_heap_alloc_offs() takes a full heap for a fatal error; a draw
 * too large for it is left out instead. */
static inline bool
heap_has_room(global struct poly_heap *heap, ulong size)
{
   return (ulong)heap->bottom + size + 64 <= heap->size;
}

/* The command of a draw of vkCmdDraw*IndirectCount, without instances if it is not counted. */
KERNEL(1)
panlib_gs_draw_if_counted(global uint32_t *out_draw,
                          constant uint *in_draw,
                          constant uint *draw_count,
                          uint32_t draw_id,
                          uint32_t words)
{
   for (uint i = 0; i < 5; i++)
      out_draw[i] = i < words ? in_draw[i] : 0;
   if (draw_id >= draw_count[0])
      out_draw[1] = 0;
}

KERNEL(16)
panlib_unroll_restart(global uint32_t *out_draw,
                      global struct poly_heap *heap,
                      constant uint *in_draw,
                      uint64_t index_buffer,
                      uint32_t index_buffer_range_el,
                      uint32_t index_size_log2,
                      uint32_t restart_index,
                      uint32_t flatshade_first,
                      uint mode__11)
{
   const uint32_t index_size_B = 1 << index_size_log2;
   const enum mesa_prim mode = poly_uncompact_prim(mode__11);
   const ulong max_size = (ulong)u_decomposed_prims_for_vertices(mode, in_draw[0]) *
                          mesa_vertices_per_prim(mode) * index_size_B;

   /* One subgroup, and its first thread is the one that allocates. */
   if (!sub_group_broadcast((uint)heap_has_room(heap, max_size), 0)) {
      if (cl_local_id.x == 0) {
         for (uint i = 0; i < 5; i++)
            out_draw[i] = 0;
      }
      return;
   }

   poly_unroll_restart(out_draw, heap, in_draw, index_buffer,
                       index_buffer_range_el, index_size_B, restart_index,
                       flatshade_first, mode, NULL);
}

KERNEL(1)
panlib_gs_setup_indirect(global struct poly_vertex_params *vp /* output */,
                         global struct poly_geometry_params *gp /* output */,
                         global struct poly_heap *heap,
                         uint64_t index_buffer,
                         uint32_t index_size_B /* 0 if no index bffer */,
                         uint32_t index_buffer_range_el,
                         constant uint *draw,
                         uint64_t vs_outputs /* Vertex (TES) output mask */,
                         uint prim /* Input primitive type, mesa_prim */,
                         uint is_prefix_summing,
                         uint max_indices,
                         uint shape /* poly_gs_shape */)
{
   const ulong vertices = (ulong)draw[0] * draw[1];
   const ulong prims = (ulong)u_decomposed_prims_for_vertices(prim, draw[0]) * draw[1];
   ulong size = vertices * poly_tcs_in_size(1, vs_outputs);

   if (is_prefix_summing)
      size += prims * gp->count_buffer_stride;
   if (shape == POLY_GS_SHAPE_DYNAMIC_INDEXED)
      size += prims * max_indices * 4;

   if (prims == 0 || !heap_has_room(heap, size)) {
      vp->grid[0] = vp->grid[1] = 0;
      gp->grid[0] = gp->grid[1] = 0;
      gp->draw.index_count = gp->draw.instance_count = gp->draw.first_index = 0;
      return;
   }

   poly_gs_setup_indirect(index_buffer, draw, vp, gp, heap, vs_outputs,
                          index_size_B, index_buffer_range_el, prim,
                          is_prefix_summing, max_indices, shape);
}
#endif
