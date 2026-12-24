/*
 * Copyright © 2026 Collabora Ltd.
 * SPDX-License-Identifier: MIT
 */

/* Draws with a geometry shader, included by panvk_vX_cmd_draw.c. The stages are those
 * panvk_compile_gs() and panvk_compile_sw_vs() make with src/poly:
 *
 *  compute subqueue:  [unroll primitive restart] [set up an indirect draw] vertex shader,
 *                     [geometry shader, when it writes memory or its own index buffer]
 *  vertex/tiler one:  waits for that, then draws with the rasterization variant.
 *
 * Everything the stages hand to each other is allocated for the one draw: by the CPU when it knows
 * the sizes, otherwise from the device's poly heap by the GPU. */

#ifndef PANVK_POLY_DRAW_H
#define PANVK_POLY_DRAW_H

#if PAN_ARCH >= 10

/* What one draw may store of its vertex shader's outputs, or as indices. */
#define PANVK_POLY_MAX_DRAW_BYTES (1ull << 30)
/* Draws one indirect call is taken apart into. */
#define PANVK_POLY_MAX_MULTI_DRAW 4096

static void
poly_skipped(const char *why)
{
   static uint32_t seen;

   if (!p_atomic_xchg(&seen, 1))
      mesa_logw("panvk: draw with a geometry shader left out: %s", why);
}

/* The commands of an indirect draw the GPU has to look at first. */
static bool
poly_unroll_restart_draw(struct panvk_cmd_buffer *cmdbuf, struct panvk_draw_info *draw)
{
   struct panvk_device *dev = to_panvk_device(cmdbuf->vk.base.device);
   const struct vk_dynamic_graphics_state *dyns = &cmdbuf->vk.dynamic_graphics_state;

   if (!draw->indirect.buffer_dev_addr) {
      const VkDrawIndexedIndirectCommand cmd = {
         .indexCount = draw->vertex.count,
         .instanceCount = draw->instance.count,
         .firstIndex = draw->index.offset,
         .vertexOffset = draw->vertex.base,
         .firstInstance = draw->instance.base,
      };

      draw->indirect.buffer_dev_addr =
         panvk_cmd_upload_dev_mem(cmdbuf, desc, &cmd, sizeof(cmd), 4).gpu;
   }

   struct pan_ptr out =
      panvk_cmd_alloc_dev_mem(cmdbuf, desc, sizeof(VkDrawIndexedIndirectCommand), 4);
   if (!draw->indirect.buffer_dev_addr || !out.gpu)
      return false;

   const struct panlib_unroll_restart_args args = {
      .out_draw = out.gpu,
      .heap = panvk_priv_mem_dev_addr(dev->poly_heap.state),
      .in_draw = draw->indirect.buffer_dev_addr,
      .index_buffer = draw->index.buffer_dev_addr,
      .index_buffer_range_el = draw->index.buffer_size / draw->index.index_size,
      .index_size_log2 = util_logbase2(draw->index.index_size),
      .restart_index = u_uintN_max(draw->index.index_size * 8),
      .flatshade_first =
         dyns->rs.provoking_vertex == VK_PROVOKING_VERTEX_MODE_FIRST_VERTEX_EXT,
   };
   struct panvk_precomp_ctx ctx = panvk_per_arch(precomp_cs)(cmdbuf);
   panlib_unroll_restart_struct(&ctx, panlib_1d(1), PANLIB_BARRIER_CSF_WAIT, args,
                                poly_compact_prim(draw->prim));

   *draw = (struct panvk_draw_info){
      .index.index_size = draw->index.index_size,
      .index.buffer_dev_addr = dev->poly_heap.buffer->addr.dev,
      .index.buffer_size = PANVK_POLY_HEAP_SIZE,
      .indirect.buffer_dev_addr = out.gpu,
      .indirect.draw_count = 1,
      .prim = u_decomposed_prim(draw->prim),
   };
   return true;
}

/* The parameters both compute stages and the rasterization variant read. */
static bool
poly_prepare_params(struct panvk_cmd_buffer *cmdbuf, const struct panvk_draw_info *draw,
                    const struct panvk_shader_variant *vs)
{
   const struct poly_gs_info *gsi = &cmdbuf->state.gfx.gs.shader->gs_info;
   struct poly_vertex_params *vp = &cmdbuf->state.gfx.poly.vp;
   struct poly_geometry_params *gp = &cmdbuf->state.gfx.poly.gp;
   const bool indirect = draw->indirect.buffer_dev_addr != 0;
   const bool dynamic = gsi->shape == POLY_GS_SHAPE_DYNAMIC_INDEXED;
   /* panvk_poly_make_compute() */
   const uint32_t wg_size[3] = {1, 1, 1};

   poly_vertex_params_init(vp, vs->info.outputs_written, wg_size);
   poly_geometry_params_init(gp, draw->prim, wg_size);

   if (draw->index.index_size) {
      const uint32_t range_el = draw->index.buffer_size / draw->index.index_size;

      vp->index_size_B = draw->index.index_size;
      vp->index_buffer = poly_index_buffer(draw->index.buffer_dev_addr, range_el,
                                           draw->index.offset, draw->index.index_size,
                                           PAN_SHADER_OOB_ADDRESS);
      vp->index_buffer_range_el = poly_index_buffer_range_el(range_el, draw->index.offset);
   }

   if (!indirect) {
      const uint64_t vertices = (uint64_t)draw->vertex.count * draw->instance.count;
      const uint64_t vb_size = vertices * poly_tcs_in_size(1, vs->info.outputs_written);
      const uint64_t indices =
         dynamic ? (uint64_t)gsi->max_indices * draw->instance.count *
                      u_decomposed_prims_for_vertices(draw->prim, draw->vertex.count)
                 : 0;

      if (vb_size > PANVK_POLY_MAX_DRAW_BYTES || indices * 4 > PANVK_POLY_MAX_DRAW_BYTES) {
         poly_skipped("too many vertices");
         return false;
      }

      poly_vertex_params_set_draw(vp, draw->vertex.count, draw->instance.count);
      poly_geometry_params_set_draw(gp, draw->prim, gsi->shape, gsi->max_indices,
                                    draw->vertex.count, draw->instance.count);

      /* A geometry shader may read outputs nobody writes: those come out of the null sink. */
      vp->output_buffer = vb_size ? panvk_cmd_alloc_dev_mem(cmdbuf, tls, vb_size, 64).gpu
                                  : PAN_SHADER_OOB_ADDRESS;
      if (!vp->output_buffer)
         return false;
      if (dynamic) {
         gp->output_index_buffer = panvk_cmd_alloc_dev_mem(cmdbuf, tls, indices * 4, 64).gpu;
         if (!gp->output_index_buffer)
            return false;
      }
   }

   if (gsi->shape == POLY_GS_SHAPE_STATIC_INDEXED) {
      gp->output_index_buffer =
         panvk_cmd_upload_dev_mem(cmdbuf, desc, gsi->topology,
                                  gsi->max_indices * poly_gs_index_size(gsi->shape), 4).gpu;
      if (!gp->output_index_buffer)
         return false;
   }

   cmdbuf->state.gfx.poly.vp_addr =
      panvk_cmd_upload_dev_mem(cmdbuf, desc, vp, sizeof(*vp), 8).gpu;
   cmdbuf->state.gfx.poly.gp_addr =
      panvk_cmd_upload_dev_mem(cmdbuf, desc, gp, sizeof(*gp), 8).gpu;
   return cmdbuf->state.gfx.poly.vp_addr && cmdbuf->state.gfx.poly.gp_addr;
}

/* The vertex shader's push uniforms. params: the application's indirect command, whose first
 * vertex and instance only the command stream can put there. */
static uint64_t
poly_vs_push_uniforms(struct panvk_cmd_buffer *cmdbuf, const struct panvk_shader_variant *vs,
                      uint64_t params, bool indexed)
{
   const bool vertex = shader_uses_sysval(vs, graphics, vs.first_vertex);
   const bool instance = shader_uses_sysval(vs, graphics, vs.base_instance);
   struct pan_ptr fau;

   if (panvk_per_arch(cmd_prepare_gfx_push_uniforms)(cmdbuf, vs, &fau, 1) != VK_SUCCESS)
      return 0;
   if (!params || !(vertex || instance))
      return fau.gpu;

   struct cs_builder *b = panvk_get_cs_builder(cmdbuf, PANVK_SUBQUEUE_COMPUTE);
   struct cs_index addr = cs_scratch_reg64(b, 0);
   struct cs_index base = cs_scratch_reg_tuple(b, 2, 2);

   cs_move64_to(b, addr, params);
   cs_load_to(b, base, addr, BITFIELD_MASK(2),
              indexed ? offsetof(VkDrawIndexedIndirectCommand, vertexOffset)
                      : offsetof(VkDrawIndirectCommand, firstVertex));
   cs_move64_to(b, addr, fau.gpu);
   if (vertex)
      cs_store32(b, cs_scratch_reg32(b, 2), addr,
                 shader_remapped_sysval_offset(vs, sysval_offset(graphics, vs.first_vertex)));
   if (instance)
      cs_store32(b, cs_scratch_reg32(b, 3), addr,
                 shader_remapped_sysval_offset(vs, sysval_offset(graphics, vs.base_instance)));
   cs_flush_stores(b);
   return fau.gpu;
}

/* Records the compute half of a draw and turns *draw into the one for the tiler. False: there is
 * nothing to draw. Called once the descriptors are there. */
static bool
panvk_poly_run(struct panvk_cmd_buffer *cmdbuf, struct panvk_draw_info *draw,
               const struct panvk_shader_variant *fs)
{
   struct panvk_device *dev = to_panvk_device(cmdbuf->vk.base.device);
   const struct panvk_shader *gs = cmdbuf->state.gfx.gs.shader;
   const struct panvk_shader_variant *main = &gs->variants[PANVK_GS_VARIANT_MAIN];
   const struct panvk_shader_variant *vs = panvk_shader_sw_vs_variant(cmdbuf->state.gfx.vs.shader);
   const struct poly_gs_info *gsi = &gs->gs_info;
   const struct panvk_draw_info app = *draw;
   struct panvk_draw_info in = *draw;
   uint64_t params = in.indirect.buffer_dev_addr;
   const bool indirect = params || in.index.restart_enable;

#if PAN_ARCH == 15
   panvk_per_arch(g2_flush_lazy_waits)(cmdbuf, PANVK_SUBQUEUE_COMPUTE);
   if (vs->info.reads_images || main->info.reads_images)
      panvk_per_arch(g2_inv_now)(cmdbuf, PANVK_SUBQUEUE_COMPUTE);
#endif
   /* The compute stages use the thread storage of the draw. */
   if (update_tls(cmdbuf) != VK_SUCCESS || prepare_blend(cmdbuf) != VK_SUCCESS)
      return false;

   if (indirect) {
      const VkResult result = panvk_per_arch(cmd_init_poly_heap)(cmdbuf);

      if (result != VK_SUCCESS) {
         vk_command_buffer_set_error(&cmdbuf->vk, result);
         return false;
      }
   }

   if (in.indirect.count_buffer_dev_addr) {
      struct pan_ptr out =
         panvk_cmd_alloc_dev_mem(cmdbuf, desc, sizeof(VkDrawIndexedIndirectCommand), 4);
      if (!out.gpu)
         return false;

      const struct panlib_gs_draw_if_counted_args args = {
         .out_draw = out.gpu,
         .in_draw = params,
         .draw_count = in.indirect.count_buffer_dev_addr,
         .draw_id = cmdbuf->state.gfx.poly.draw_id,
         .words = in.index.index_size ? 5 : 4,
      };
      struct panvk_precomp_ctx ctx = panvk_per_arch(precomp_cs)(cmdbuf);
      panlib_gs_draw_if_counted_struct(&ctx, panlib_1d(1), PANLIB_BARRIER_CSF_WAIT, args);
      in.indirect.buffer_dev_addr = params = out.gpu;
      in.indirect.count_buffer_dev_addr = 0;
   }

   /* The vertex shader reads its attributes on the compute subqueue. */
   if (params)
      patch_vs_attribs(cmdbuf, &in, PANVK_SUBQUEUE_COMPUTE);
   cmdbuf->state.gfx.poly.vs_patched = cmdbuf->state.gfx.vs.desc_repeat_count != 0;
   cmdbuf->state.gfx.vs.desc_repeat_count = 0;

   if (in.index.restart_enable && !poly_unroll_restart_draw(cmdbuf, &in))
      return false;
   if (!poly_prepare_params(cmdbuf, &in, vs))
      return false;

   if (cmdbuf->vk.dynamic_graphics_state.rs.provoking_vertex ==
       VK_PROVOKING_VERTEX_MODE_LAST_VERTEX_EXT)
      cmdbuf->state.gfx.poly.provoking_vertex = 2;
   else
      cmdbuf->state.gfx.poly.provoking_vertex = in.prim == MESA_PRIM_TRIANGLE_FAN ? 1 : 0;
   panvk_per_arch(cmd_prepare_draw_sysvals)(cmdbuf, &app, fs);

   if (indirect) {
      const struct panlib_gs_setup_indirect_args args = {
         .vp = cmdbuf->state.gfx.poly.vp_addr,
         .gp = cmdbuf->state.gfx.poly.gp_addr,
         .heap = panvk_priv_mem_dev_addr(dev->poly_heap.state),
         .index_buffer = in.index.index_size ? in.index.buffer_dev_addr : 0,
         .index_size_B = in.index.index_size,
         .index_buffer_range_el =
            in.index.index_size ? in.index.buffer_size / in.index.index_size : 0,
         .draw = in.indirect.buffer_dev_addr,
         .vs_outputs = vs->info.outputs_written,
         .prim = in.prim,
         .is_prefix_summing = gsi->prefix_sum,
         .max_indices = gsi->max_indices,
         .shape = gsi->shape,
      };
      struct panvk_precomp_ctx ctx = panvk_per_arch(precomp_cs)(cmdbuf);
      panlib_gs_setup_indirect_struct(&ctx, panlib_1d(1), PANLIB_BARRIER_CSF_WAIT, args);
   }

   /* Nothing else of it is left when the rasterization variant can work out every vertex. */
   const bool run_main = main->info.writes_global || gsi->shape == POLY_GS_SHAPE_DYNAMIC_INDEXED;
   const struct poly_vertex_params *vp = &cmdbuf->state.gfx.poly.vp;
   const struct poly_geometry_params *gp = &cmdbuf->state.gfx.poly.gp;
   struct panvk_dispatch_info info = {
      .barrier = run_main ? PANVK_CSF_BARRIER_WAIT : PANVK_CSF_BARRIER_NONE,
   };

   if (indirect)
      info.indirect.buffer_dev_addr =
         cmdbuf->state.gfx.poly.vp_addr + offsetof(struct poly_vertex_params, grid);
   else
      info.direct.wg_count.x = vp->grid[0], info.direct.wg_count.y = vp->grid[1],
      info.direct.wg_count.z = 1;
   launch_gfx_cs(cmdbuf, vs, &cmdbuf->state.gfx.vs.desc,
                 poly_vs_push_uniforms(cmdbuf, vs, params, app.index.index_size != 0), &info);

   if (run_main) {
      info = (struct panvk_dispatch_info){.barrier = PANVK_CSF_BARRIER_NONE};
      if (indirect)
         info.indirect.buffer_dev_addr =
            cmdbuf->state.gfx.poly.gp_addr + offsetof(struct poly_geometry_params, grid);
      else
         info.direct.wg_count.x = gp->grid[0], info.direct.wg_count.y = gp->grid[1],
         info.direct.wg_count.z = 1;
      launch_gfx_cs(cmdbuf, main, &cmdbuf->state.gfx.gs.desc, 0, &info);
   }

   const struct panvk_cs_deps deps = {
      .src[PANVK_SUBQUEUE_COMPUTE].wait_sb_mask = dev->csf.sb.all_iters_mask,
      .dst[PANVK_SUBQUEUE_VERTEX_TILER].wait_subqueue_mask = BITFIELD_BIT(PANVK_SUBQUEUE_COMPUTE),
   };
   panvk_per_arch(emit_barrier)(cmdbuf, deps);
#if PAN_ARCH == 15
   panvk_per_arch(g2_poly_throttle)(cmdbuf);
#endif

   struct panvk_draw_info out = {.prim = gsi->mode};
   if (poly_gs_indexed(gsi->shape)) {
      out.index.index_size = poly_gs_index_size(gsi->shape);
      out.index.restart_enable = true;
      if (gsi->shape == POLY_GS_SHAPE_DYNAMIC_INDEXED && indirect) {
         /* The command says where in the heap. */
         out.index.buffer_dev_addr = dev->poly_heap.buffer->addr.dev;
         out.index.buffer_size = PANVK_POLY_HEAP_SIZE;
      } else {
         out.index.buffer_dev_addr = gp->output_index_buffer;
         out.index.buffer_size = (uint64_t)gsi->max_indices * out.index.index_size;
         if (gsi->shape == POLY_GS_SHAPE_DYNAMIC_INDEXED)
            out.index.buffer_size = (uint64_t)gp->draw.index_count * out.index.index_size;
      }
   }
   if (indirect) {
      out.indirect.buffer_dev_addr =
         cmdbuf->state.gfx.poly.gp_addr + offsetof(struct poly_geometry_params, draw);
      out.indirect.draw_count = 1;
   } else {
      out.vertex.count = gp->draw.vertex_count;
      out.instance.count = gp->draw.instance_count;
   }
   *draw = out;

   /* For the tiler, and none of it is what the last draw left there. */
   gfx_state_set_dirty(cmdbuf, VS_PUSH_UNIFORMS);
   return true;
}

/* The next draw has memory of its own, and attributes nobody moved. */
static void
panvk_poly_done(struct panvk_cmd_buffer *cmdbuf)
{
   gfx_state_set_dirty(cmdbuf, VS_PUSH_UNIFORMS);
   if (cmdbuf->state.gfx.poly.vs_patched)
      gfx_state_set_dirty(cmdbuf, VB);
   cmdbuf->state.gfx.poly.vs_patched = false;
}

static void panvk_cmd_draw_one(struct panvk_cmd_buffer *cmdbuf, struct panvk_draw_info draw);

/* One draw at a time: each has its own memory. */
static void
panvk_poly_cmd_draw(struct panvk_cmd_buffer *cmdbuf, struct panvk_draw_info draw)
{
   if (!panvk_shader_sw_vs_variant(cmdbuf->state.gfx.vs.shader)) {
      poly_skipped("its vertex shader was compiled for another stage to follow");
      return;
   }
   /* VkPhysicalDeviceVulkan11Features::multiviewGeometryShader is not supported. */
   if (cmdbuf->state.gfx.render.view_mask) {
      poly_skipped("multiview");
      return;
   }

   if (!draw.indirect.buffer_dev_addr) {
      if (!u_decomposed_prims_for_vertices(draw.prim, draw.vertex.count))
         return;
      cmdbuf->state.gfx.poly.draw_id = 0;
      panvk_cmd_draw_one(cmdbuf, draw);
      return;
   }

   uint32_t count = draw.indirect.draw_count;
   if (count > PANVK_POLY_MAX_MULTI_DRAW) {
      poly_skipped("the last ones of a very large indirect draw");
      count = PANVK_POLY_MAX_MULTI_DRAW;
   }
   draw.indirect.draw_count = 1;
   for (uint32_t i = 0; i < count; i++) {
      cmdbuf->state.gfx.poly.draw_id = i;
      panvk_cmd_draw_one(cmdbuf, draw);
      draw.indirect.buffer_dev_addr += draw.indirect.stride;
   }
}

#endif
#endif
