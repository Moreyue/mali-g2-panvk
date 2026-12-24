/*
 * Copyright 2026 Collabora Ltd.
 * SPDX-License-Identifier: MIT
 */

/* What csf/panvk_poly_draw.h and the kernels it runs share. */

#ifndef LIBPAN_POLY_H
#define LIBPAN_POLY_H

#include "poly/geometry.h"
#include "poly/tessellator.h"

/* Patches of one draw: poly_load_tess_coord() finds the patch of a vertex in the upper bits of its
 * 32-bit index. */
#define PANLIB_TESS_MAX_PATCHES (0xffffffffu / POLY_TES_PATCH_ID_STRIDE)

/* The grids and the command of a draw with tessellation, for the command stream to read. */
struct panlib_tess_draw {
   uint32_t tcs_grid[3];
   uint32_t tess_grid[3];
   struct poly_indirect_draw draw;
   uint32_t pad;
};
static_assert(sizeof(struct panlib_tess_draw) == 12 * 4, "no padding");

/* What panlib_xfb_setup() has to know about a draw that captures: struct poly_xfb_key, where its
 * parameters are, and the state of transform feedback. */
struct panlib_xfb_draw {
   uint64_t gp;        /* struct poly_geometry_params */
   uint64_t offsets;   /* uint32_t[4], bytes written to each buffer */
   uint64_t buffer[4];
   uint64_t query[4];  /* uint64_t[2] per stream: primitives written, primitives needed */
   uint32_t size[4];
   uint32_t stride[4];
   uint32_t output_end[4];
   uint32_t buffer_to_stream[4];
   int32_t count_index[4];
   int32_t static_count[4];
   uint32_t count_words;
   uint32_t buffers_written;
   uint32_t vertices_per_prim;
   /* The capture runs once per vertex, not once per primitive. */
   uint32_t per_vertex;
};
static_assert(sizeof(struct panlib_xfb_draw) == 48 * 4, "no padding");

#ifdef __OPENCL_VERSION__
/* Whether size more bytes fit. poly_heap_alloc_offs() takes a full heap for a fatal error; a draw
 * too large for it is left out instead. */
static inline bool
heap_has_room(global struct poly_heap *heap, ulong size)
{
   return (ulong)heap->bottom + size + 64 <= heap->size;
}
#endif

#endif
