/*
 * Copyright 2026 Collabora Ltd.
 * SPDX-License-Identifier: MIT
 */

#include "poly/cl/libpoly.h"
#include "poly/geometry.h"
#include "poly/nir/poly_nir.h"
#include "util/bitscan.h"
#include "util/macros.h"
#include "nir.h"
#include "nir_builder.h"
#include "nir_builder_opcodes.h"
#include "nir_intrinsics.h"
#include "nir_intrinsics_indices.h"
#include "nir_xfb_info.h"
#include "shader_enums.h"

/*
 * Transform feedback from shaders of its own, which run as compute and write
 * nothing but the captured vertices. The driver runs a kernel in front of them
 * that sets xfb_base and xfb_verts, and leaves the dispatch itself in the
 * second half of poly_geometry_params::grid. Draws that capture nothing do not
 * run any of it.
 */

nir_def *
poly_nir_load_geometry_param(nir_builder *b, uint32_t offset, uint8_t bytes)
{
   nir_def *addr =
      nir_iadd_imm(b, nir_load_geometry_param_buffer_poly(b), offset);

   return nir_load_global_constant(b, 1, bytes * 8, addr);
}

#define load_param(b, field)                                                   \
   poly_nir_load_geometry_param(                                               \
      b, offsetof(struct poly_geometry_params, field),                         \
      sizeof(((struct poly_geometry_params *)0)->field))

/* The current value of each output that is captured, as 32-bit words */
void
poly_nir_xfb_create_outputs(nir_builder *b, const nir_xfb_info *xfb,
                            nir_variable **vars)
{
   for (unsigned i = 0; i < xfb->output_count; ++i) {
      unsigned slot = xfb->outputs[i].location;

      if (!vars[slot]) {
         vars[slot] =
            nir_local_variable_create(b->impl, glsl_uvec4_type(), NULL);
         nir_store_var(b, vars[slot], nir_imm_zero(b, 4, 32), 0xf);
      }
   }
}

/* Turn a store_output into one to its variable */
void
poly_nir_xfb_store_output(nir_builder *b, nir_intrinsic_instr *intr,
                          nir_variable **vars)
{
   assert(nir_src_is_const(intr->src[1]) && "no indirect outputs");

   const unsigned slot =
      nir_intrinsic_io_semantics(intr).location + nir_src_as_uint(intr->src[1]);
   const unsigned first = nir_intrinsic_component(intr);
   nir_def *value = intr->src[0].ssa;

   b->cursor = nir_instr_remove(&intr->instr);
   if (!vars[slot])
      return;

   nir_def *comps[4];
   for (unsigned c = 0; c < 4; ++c) {
      comps[c] = c >= first && c - first < value->num_components
                    ? nir_u2u32(b, nir_channel(b, value, c - first))
                    : nir_undef(b, 1, 32);
   }
   nir_store_var(b, vars[slot], nir_vec(b, comps, 4),
                 nir_intrinsic_write_mask(intr) << first);
}

/* Write a captured vertex as the index'th one of its stream */
void
poly_nir_xfb_write_vertex(nir_builder *b, const nir_xfb_info *xfb,
                          unsigned stream, nir_variable *const *vars,
                          nir_def *index)
{
   for (unsigned i = 0; i < xfb->output_count; ++i) {
      const nir_xfb_output_info *out = &xfb->outputs[i];

      if (xfb->buffer_to_stream[out->buffer] != stream || !out->component_mask)
         continue;

      nir_def *value = nir_load_var(b, vars[out->location]);
      nir_def *addr = poly_xfb_vertex_address(
         b, nir_load_geometry_param_buffer_poly(b), index,
         nir_imm_int(b, out->buffer),
         nir_imm_int(b, xfb->buffers[out->buffer].stride),
         nir_imm_int(b, out->offset));

      nir_store_global(b, nir_channels(b, value, out->component_mask), addr,
                       .align_mul = 4);
   }
}

/* The parts of the key that say what is captured to where */
void
poly_nir_xfb_key_buffers(struct poly_xfb_key *key, const nir_xfb_info *xfb)
{
   key->buffers_written = xfb->buffers_written;
   for (unsigned i = 0; i < ARRAY_SIZE(key->buffer_to_stream); ++i) {
      key->buffer_to_stream[i] = xfb->buffer_to_stream[i];
      key->stride[i] = xfb->buffers[i].stride;
   }

   /* Any buffer that is written is treated as writing at least 1 byte. If
    * nothing is actually written, this ensures correctness with XFB queries.
    * See dEQP-VK.transform_feedback.simple.multiquery_omit_write_3.
    */
   u_foreach_bit(b, xfb->buffers_written)
      key->output_end[b] = 1;

   for (unsigned i = 0; i < xfb->output_count; ++i) {
      const nir_xfb_output_info *out = &xfb->outputs[i];
      unsigned end = out->offset + (util_bitcount(out->component_mask) * 4);

      key->output_end[out->buffer] = MAX2(key->output_end[out->buffer], end);
   }
}

static bool
lower_store(nir_builder *b, nir_intrinsic_instr *intr, void *data)
{
   if (intr->intrinsic != nir_intrinsic_store_output)
      return false;

   poly_nir_xfb_store_output(b, intr, data);
   return true;
}

static bool
lower_vertex_id(nir_builder *b, nir_intrinsic_instr *intr, void *data)
{
   b->cursor = nir_before_instr(&intr->instr);

   if (intr->intrinsic == nir_intrinsic_load_vertex_id ||
       intr->intrinsic == nir_intrinsic_load_raw_vertex_id) {
      nir_def *id = poly_xfb_vertex_id(
         b, load_param(b, input_topology),
         nir_channel(b, nir_load_global_invocation_id(b, 32), 0),
         load_param(b, grid[3]), nir_ieq_imm(b, nir_load_provoking_last(b), 0));

      nir_def_replace(&intr->def, poly_nir_load_vertex_id(b, id));
      return true;
   } else if (intr->intrinsic == nir_intrinsic_load_instance_id) {
      nir_def_replace(&intr->def,
                      nir_channel(b, nir_load_global_invocation_id(b, 32), 1));
      return true;
   }

   return false;
}

/*
 * Capture from a vertex shader, or from a tess eval shader poly_nir_lower_tes()
 * made into a compute shader, with I/O lowered. It runs once for each vertex of
 * each primitive: (vertices of an instance's primitives, instances, 1). Vertices
 * that primitives share are shaded again, which spares storing them in between.
 */
bool
poly_nir_lower_vertex_xfb(nir_shader *s, struct poly_xfb_key *key)
{
   const nir_xfb_info *xfb = s->xfb_info;
   nir_function_impl *impl = nir_shader_get_entrypoint(s);
   nir_variable *vars[NUM_TOTAL_VARYING_SLOTS] = {NULL};

   *key = (struct poly_xfb_key){
      .streams = 1,
      .count_index = {-1, -1, -1, -1},
      .static_count = {1, 0, 0, 0},
      .invocations = 1,
   };
   poly_nir_xfb_key_buffers(key, xfb);

   poly_nir_strip_side_effects(s);

   nir_builder b = nir_builder_at(nir_before_impl(impl));
   poly_nir_xfb_create_outputs(&b, xfb, vars);
   nir_shader_intrinsics_pass(s, lower_store, nir_metadata_control_flow, vars);
   if (s->info.stage == MESA_SHADER_VERTEX) {
      nir_shader_intrinsics_pass(s, lower_vertex_id, nir_metadata_control_flow,
                                 NULL);
   }

   b.cursor = nir_after_impl(impl);
   nir_def *id = nir_load_global_invocation_id(&b, 32);
   nir_def *index =
      nir_iadd(&b, nir_imul(&b, nir_channel(&b, id, 1), load_param(&b, grid[3])),
               nir_channel(&b, id, 0));

   nir_push_if(&b, nir_ult(&b, index, load_param(&b, xfb_verts[0])));
   poly_nir_xfb_write_vertex(&b, xfb, 0, vars, index);
   nir_pop_if(&b, NULL);

   return nir_progress(true, impl, nir_metadata_none);
}
