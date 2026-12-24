/*
 * Copyright 2026 Collabora Ltd.
 * SPDX-License-Identifier: MIT
 */

#include "poly/cl/restart.h"
#include "poly/geometry.h"
#include "libpan_poly.h"

#if PAN_ARCH >= 10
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

/* Before the dispatch that captures a draw: how many primitives fit, where they go, and how large
 * that dispatch is, which ends up in the second half of the grid. One thread, since a draw starts
 * where the one before it ended. */
KERNEL(1)
panlib_xfb_setup(global struct panlib_xfb_draw *d)
{
   global struct poly_geometry_params *gp = (global struct poly_geometry_params *)d->gp;
   global uint32_t *offsets = (global uint32_t *)d->offsets;
   const uint32_t vpp = d->vertices_per_prim;
   /* input_primitives is not written for an indirect draw that is left out. */
   const uint32_t in = gp->grid[0] * gp->grid[1];
   uint32_t needed[4], prims[4];
   bool any = false;

   if (d->count_words) {
      global uint32_t *count = gp->count_buffer;

      for (uint32_t w = 0; w < d->count_words; w++) {
         uint32_t sum = 0;

         for (uint32_t i = 0; i < in; i++) {
            sum += count[i * d->count_words + w];
            count[i * d->count_words + w] = sum;
         }
      }
   }

   for (uint32_t s = 0; s < 4; s++) {
      if (d->static_count[s] >= 0)
         needed[s] = in * (uint32_t)d->static_count[s];
      else
         needed[s] =
            in ? gp->count_buffer[(in - 1) * d->count_words + (uint32_t)d->count_index[s]] : 0;
      prims[s] = needed[s];
   }

   for (uint32_t b = 0; b < 4; b++) {
      if (!(d->buffers_written & (1u << b)))
         continue;

      const uint32_t s = d->buffer_to_stream[b];
      const uint32_t left =
         d->buffer[b] && offsets[b] < d->size[b] ? d->size[b] - offsets[b] : 0;
      uint32_t fit = 0;

      if (d->stride[b])
         fit = left / (vpp * d->stride[b]);
      else if (left && left >= d->output_end[b])
         fit = 0xffffffffu;
      prims[s] = min(prims[s], fit);
   }

   for (uint32_t b = 0; b < 4; b++) {
      if (!(d->buffers_written & (1u << b)))
         continue;

      const uint32_t s = d->buffer_to_stream[b];

      gp->xfb_base[b] = (global uchar *)(d->buffer[b] + offsets[b]);
      offsets[b] += prims[s] * vpp * d->stride[b];
   }

   for (uint32_t s = 0; s < 4; s++) {
      bool captured = false;

      for (uint32_t b = 0; b < 4; b++)
         captured |= (d->buffers_written & (1u << b)) && d->buffer_to_stream[b] == s;
      if (!captured)
         prims[s] = 0;

      gp->xfb_verts[s] = prims[s] * vpp;
      any |= prims[s] != 0;

      global uint64_t *query = (global uint64_t *)d->query[s];
      if (query) {
         query[0] += prims[s];
         query[1] += needed[s];
      }
   }

   gp->grid[3] = any ? gp->grid[0] * (d->per_vertex ? vpp : 1) : 0;
   gp->grid[4] = any ? gp->grid[1] : 0;
   gp->grid[5] = any ? 1 : 0;
}

/* vkCmdDrawIndirectByteCount as a VkDrawIndirectCommand */
KERNEL(1)
panlib_xfb_draw_byte_count(global uint32_t *out_draw, constant uint32_t *counter,
                           uint32_t counter_offset, uint32_t stride, uint32_t instance_count,
                           uint32_t first_instance)
{
   const uint32_t bytes = *counter > counter_offset ? *counter - counter_offset : 0;

   out_draw[0] = bytes / stride;
   out_draw[1] = instance_count;
   out_draw[2] = 0;
   out_draw[3] = first_instance;
}
#endif
