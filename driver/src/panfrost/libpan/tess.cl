/*
 * Copyright 2026 XclipseTools
 * SPDX-License-Identifier: MIT
 */

/*
 * Tessellation, which the hardware has no stage for: the fixed-function
 * tessellator from src/poly runs here as three precompiled kernels between the tess control
 * shader and the tess eval shader (see jm/panvk_vX_cmd_draw.c and csf/panvk_poly_draw.h).
 *
 *   panlib_tess_*       (COUNT)        one thread per patch: how many indices it produces
 *   panlib_tess_prefix_sum             one thread: prefix sum, index buffer allocation
 *   panlib_tess_*       (WITH_COUNTS)  one thread per patch: domain points and indices
 *
 * An indirect draw runs panlib_tess_setup_indirect first. Its patch count is only known once
 * that has run, so the tessellator's grid is a fixed size and each thread walks the patches at
 * a stride of the grid.
 */

#include "compiler/libcl/libcl.h"
#include "genxml/gen_macros.h"
#include "lib/pan_encoder.h"
#include "poly/cl/tessellator.h"
#include "libpan_poly.h"

#if (PAN_ARCH >= 6 && PAN_ARCH <= 7) || PAN_ARCH >= 10

KERNEL(1)
panlib_tess_isoline(constant struct poly_tess_params *p, uint32_t mode)
{
   for (uint patch = cl_global_id.x; patch < p->nr_patches; patch += cl_global_size.x)
      poly_tess_isoline_process(p, patch, (enum poly_tess_mode)mode);
}

KERNEL(1)
panlib_tess_tri(constant struct poly_tess_params *p, uint32_t mode)
{
   for (uint patch = cl_global_id.x; patch < p->nr_patches; patch += cl_global_size.x)
      poly_tess_tri_process(p, patch, (enum poly_tess_mode)mode);
}

KERNEL(1)
panlib_tess_quad(constant struct poly_tess_params *p, uint32_t mode)
{
   for (uint patch = cl_global_id.x; patch < p->nr_patches; patch += cl_global_size.x)
      poly_tess_quad_process(p, patch, (enum poly_tess_mode)mode);
}
#endif

#if PAN_ARCH >= 6 && PAN_ARCH <= 7
/*
 * An indirect tessellated draw: the vertex and instance counts are in the argument buffer, so
 * this sizes on the GPU what emit_tess_jobs sizes on the CPU for a direct draw. The patch counts
 * go in *p, the per-patch arrays come from the heap, and the tess control job gets its grid.
 * The job was queued as NOT_STARTED and becomes COMPUTE here, or NULL when there is no patch or
 * no room in the heap; nr_patches is then 0, which the tessellator and the tess eval job read as
 * nothing to draw.
 *
 * reset_heap: as in panlib_tess_prefix_sum, which does not rewind for an indirect draw because
 * the arrays allocated here already live in the heap.
 *
 * num_wg_x/y: the tess control shader's num_work_groups sysvals, or the memory sink.
 */
KERNEL(1)
panlib_tess_setup_indirect(global struct poly_tess_params *p, constant uint32_t *cmd,
                           uint32_t reset_heap, global uint8_t *tcs_job, uint32_t tcs_local,
                           global uint32_t *num_wg_x, global uint32_t *num_wg_y)
{
   global struct poly_heap *heap = p->heap;
   if (reset_heap)
      heap->bottom = 0;

   uint ppi = cmd[0] / p->input_patch_size;
   uint instances = cmd[1];
   ulong n = (ulong)ppi * instances;

   /* tcs_buffer, coord_allocs, counts, each 16-byte aligned. */
   const ulong stride_B = p->tcs_stride_el * 4;
   const ulong size_B = n * (stride_B + 8) + 32;
   const uint bottom = heap->bottom;
   if (n == 0 || n > 0xffffffu || bottom + size_B + 16 >= heap->size) {
      ppi = instances = 0;
      n = 0;
   }

   global uchar *blob = heap->base + bottom;
   const uint coord_off = align((uint)(n * stride_B), 16);
   const uint counts_off = coord_off + align((uint)n * 4, 16);
   p->tcs_buffer = (global float *)blob;
   p->coord_allocs = (global uint *)(blob + coord_off);
   p->counts = (global uint32_t *)(blob + counts_off);
   p->patches_per_instance = ppi;
   p->nr_patches = n;
   heap->bottom = bottom + align(counts_off + (uint)n * 4, 16);

   struct mali_job_header_packed hdr;
   pan_pack(&hdr, JOB_HEADER, cfg) {
      cfg.type = n ? MALI_JOB_TYPE_COMPUTE : MALI_JOB_TYPE_NULL;
   }
   pan_merge((global struct mali_job_header_packed *)tcs_job, &hdr, JOB_HEADER);
   if (!n)
      return;

   pan_pack_work_groups_compute(
      (global struct mali_invocation_packed *)(tcs_job +
                                               pan_section_offset(COMPUTE_JOB, INVOCATION)),
      ppi, instances, 1, tcs_local, 1, 1, false, false);
   *num_wg_x = ppi;
   *num_wg_y = instances;
}

/*
 * Serial on purpose: one thread, one pass over the patch counts. The draws this serves have
 * hundreds of patches, not millions, and a single thread needs no local memory or barriers.
 *
 * reset_heap: the first tessellated draw of a batch rewinds the heap. kbase runs a batch to
 * completion before the next one starts, so nothing earlier can still be reading it, and a
 * command buffer submitted twice starts from the same place both times.
 *
 * out: { total indices, index buffer offset in elements from the heap base, total primitives }.
 * total is 0 when the heap cannot take the index buffer, which drops the draw instead of
 * overrunning memory. A geometry shader after the tess eval shader runs on the primitive count.
 */
KERNEL(1)
panlib_tess_prefix_sum(global struct poly_tess_params *p, uint32_t reset_heap,
                       global uint32_t *out)
{
   if (reset_heap)
      p->heap->bottom = 0;

   uint total = 0;
   for (uint i = 0; i < p->nr_patches; i++) {
      total += p->counts[i];
      p->counts[i] = total;
   }

   uint size_B = align(total * 4, 16);
   uint bottom = p->heap->bottom;
   if (bottom + size_B + 16 >= p->heap->size) {
      /* Every patch gets zero indices; WITH_COUNTS then writes nothing. */
      for (uint i = 0; i < p->nr_patches; i++)
         p->counts[i] = 0;
      total = 0;
      size_B = 0;
   }

   p->heap->bottom = bottom + size_B;
   p->index_buffer = (global uint32_t *)(p->heap->base + bottom);

   out[0] = total;
   out[1] = bottom / 4;
   out[2] = total / (p->points_mode ? 1 : p->isolines ? 2 : 3);
}

#endif

#if PAN_ARCH >= 10
/*
 * An indirect draw: sizes here what poly_run_tess() sizes on the CPU for a direct one. Nothing
 * runs after this, and nothing is drawn, when there is no patch or no room in the heap.
 */
KERNEL(1)
panlib_tess_setup(global struct poly_vertex_params *vp /* vertex shader outputs */,
                  global struct poly_tess_params *p,
                  global struct panlib_tess_draw *out,
                  constant uint *cmd,
                  uint64_t index_buffer,
                  uint32_t index_size_B /* 0 if no index buffer */,
                  uint32_t index_buffer_range_el)
{
   global struct poly_heap *heap = p->heap;
   const uint ppi = cmd[0] / p->input_patch_size;
   const uint instances = cmd[1];
   const uint vertices = ppi * p->input_patch_size;
   const ulong patches = (ulong)ppi * instances;
   const ulong vb_size = (ulong)vertices * instances * poly_tcs_in_size(1, vp->outputs);
   const ulong tcs_size = patches * p->tcs_stride_el * 4;

   if (patches == 0 || patches > PANLIB_TESS_MAX_PATCHES ||
       !heap_has_room(heap, vb_size + tcs_size + patches * 8 + 4 * 16)) {
      for (uint i = 0; i < 3; i++)
         out->tcs_grid[i] = out->tess_grid[i] = 0;
      vp->grid[0] = vp->grid[1] = 0;
      p->nr_patches = 0;
      return;
   }

   /* Vertices that make no whole patch are left out: a patch is found by its number. */
   poly_vertex_params_set_draw(vp, vertices, instances);
   if (index_size_B) {
      vp->index_buffer = poly_index_buffer(index_buffer, index_buffer_range_el, cmd[2],
                                           index_size_B, nir_load_ro_sink_address_poly());
      vp->index_buffer_range_el = poly_index_buffer_range_el(index_buffer_range_el, cmd[2]);
   }
   vp->output_buffer = (uintptr_t)poly_heap_alloc(heap, vb_size, 16);

   p->tcs_buffer = poly_heap_alloc(heap, tcs_size, 16);
   p->coord_allocs = poly_heap_alloc(heap, patches * 4, 16);
   p->counts = poly_heap_alloc(heap, patches * 4, 16);
   p->patches_per_instance = ppi;
   p->nr_patches = patches;

   out->tcs_grid[0] = ppi;
   out->tcs_grid[1] = instances;
   out->tess_grid[0] = patches;
   out->tcs_grid[2] = out->tess_grid[1] = out->tess_grid[2] = 1;
}

/*
 * Sums up the counts of the patches and allocates the index buffer. One subgroup, that takes as
 * many patches at a time as it has threads.
 *
 * The domain points are allocated patch by patch when they are written. No patch has more of them
 * than indices, so that room for all of them can be made sure of here: without it the draw is
 * dropped, as nothing may run into the end of the heap. For that nothing else can allocate in
 * between, which is why the draw after this one waits for the tessellator.
 */
KERNEL(16)
panlib_tess_alloc_indices(global struct poly_tess_params *p,
                          global struct panlib_tess_draw *out)
{
   const uint nr = p->nr_patches;
   const uint id = cl_local_id.x;
   ulong total = 0;

   for (uint first = 0; first < nr; first += 16) {
      const uint i = first + id;
      const uint sum = sub_group_scan_inclusive_add(i < nr ? p->counts[i] : 0);

      if (i < nr)
         p->counts[i] = (uint)total + sum;
      total += sub_group_broadcast(sum, 15);
   }

   if (id != 0)
      return;

   out->draw = (struct poly_indirect_draw){.instance_count = 1};
   if (total == 0 ||
       !heap_has_room(p->heap, total * (4 + sizeof(struct poly_tess_point)) + nr * 16ul + 16)) {
      p->nr_patches = 0;
      for (uint i = 0; i < 3; i++)
         out->tess_grid[i] = 0;
      return;
   }

   const uint offset = poly_heap_alloc_offs(p->heap, total * 4, 16);

   p->index_buffer = (global uint32_t *)(p->heap->base + offset);
   out->draw.index_count = total;
   out->draw.first_index = offset / 4;
}
#endif
