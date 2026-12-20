/*
 * Copyright 2025 Arm Ltd.
 * SPDX-License-Identifier: MIT
 */

#include "compiler.h"

struct lower_spill_ctx {
   bi_context *shader;
   uint32_t *sizes;
   /* If bi_index::memory, tls_loc[idx.value] is valid. */
   uint32_t *tls_loc;
   /* Bytes of spill memory used so far. */
   uint32_t spill_count;
};

static void
lower_memmov(struct lower_spill_ctx* ctx, bi_instr *I, uint32_t tls_base)
{
   assert(I->op == BI_OPCODE_MEMMOV);
   assert(I->nr_srcs == 1 && I->nr_dests == 1);
   assert(I->src[0].memory || I->dest[0].memory);

   bi_builder b = bi_init_builder(ctx->shader, bi_before_instr(I));

   bi_index src = I->src[0];
   bi_index dst = I->dest[0];

   if (I->src[0].memory) {
      unsigned offset = ctx->tls_loc[src.value];
      unsigned bits = ctx->sizes[src.value] * 32;
      assert(bits <= 128);
      bi_load_tl(&b, bits, dst, tls_base + offset);
   } else {
      unsigned offset = ctx->tls_loc[dst.value];
      unsigned bits = ctx->sizes[dst.value] * 32;
      assert(bits <= 128);
      bi_store_tl(&b, bits, src, tls_base + offset);
   }

   bi_remove_instruction(I);
}

/* For vector phis, bi_out_of_ssa expects the width in bi_instr::table. */
static void
lower_phi_size(struct lower_spill_ctx *ctx, bi_instr *I)
{
   assert(I->op == BI_OPCODE_PHI);
   assert(I->nr_dests == 1);

#ifndef NDEBUG
   /* Sanity check. */

   unsigned words = 1;
   words = MAX2(words, ctx->sizes[I->dest[0].value]);

   bi_foreach_ssa_src(I, s)
      words = MAX2(words, ctx->sizes[I->src[s].value]);

   assert(words == ctx->sizes[I->dest[0].value]);
#endif

   I->table = ctx->sizes[I->dest[0].value];
   assert(I->table <= 4);
}

static void
lower_mem_phi(struct lower_spill_ctx *ctx, bi_instr *I, uint32_t tls_base)
{
   assert(I->op == BI_OPCODE_PHI);
   assert(I->nr_dests == 1);

   /* PHIs get lowered in bi_out_of_ssa, which expects memory operands to
    * provide the actual TLS offset as bi_index::value.
    */

   if (I->dest[0].memory) {
      const bi_index dst = I->dest[0];
      I->dest[0].value = tls_base + ctx->tls_loc[dst.value];
   }

   bi_foreach_src(I, s) {
      const bi_index src = I->src[s];
      if (!src.memory)
         continue;

      assert(ctx->tls_loc[src.value] != UINT32_MAX && "Undefined source");
      I->src[s].value = tls_base + ctx->tls_loc[src.value];
   }
}

static void
assign_tls_locations(struct lower_spill_ctx *ctx) {
   bi_foreach_instr_global(ctx->shader, I) {
      bi_foreach_ssa_dest(I, d) {
         bi_index dst = I->dest[d];
         if (!dst.memory)
            continue;

         assert(I->op == BI_OPCODE_MEMMOV || I->op == BI_OPCODE_PHI);
         assert(ctx->tls_loc[dst.value] == UINT32_MAX && "Broken SSA");

         unsigned size = ctx->sizes[dst.value];
         unsigned alignment = (size <= 1) ? 4 : (size == 2) ? 8 : 16;

         ctx->spill_count = ALIGN_POT(ctx->spill_count, alignment);
         ctx->tls_loc[dst.value] = ctx->spill_count;
         ctx->spill_count += 4 * size;
      }
   }
}

/*
 * PAN_G2_SPILL: one slot per web of spilled phis.
 *
 * A spilled phi whose slot differs from the slots of its sources costs a load and a store on
 * every incoming edge, also for the values the predecessor never touched. A shader that keeps
 * its state in variables across a loop around a switch has one phi per variable at the end of
 * every case, so those copies are most of its instructions. The memory values are still in SSA
 * form here: a phi and a source can have the same slot when neither is live where the other is
 * defined.
 */
#define G2_MAX_SPILL_VALUES 16384

struct g2_webs {
   /* Memory values: SSA index to dense id (UINT32_MAX for the others) and back */
   uint32_t *id, *value;
   unsigned n;

   /* Union-find over the dense ids; the members of a web form a circular list */
   uint32_t *parent, *next, *count;

   /* One row per value. The row of a web's root is the union of its members' rows. */
   BITSET_WORD *adj;
   unsigned words;
};

static BITSET_WORD *
g2_row(struct g2_webs *w, uint32_t id)
{
   return w->adj + (size_t)id * w->words;
}

static uint32_t
g2_root(struct g2_webs *w, uint32_t id)
{
   while (w->parent[id] != id) {
      w->parent[id] = w->parent[w->parent[id]];
      id = w->parent[id];
   }
   return id;
}

static void
g2_interfere(struct g2_webs *w, uint32_t a, uint32_t b)
{
   if (a != b) {
      BITSET_SET(g2_row(w, a), b);
      BITSET_SET(g2_row(w, b), a);
   }
}

static void
g2_define(struct g2_webs *w, uint32_t def, const BITSET_WORD *live)
{
   unsigned l;
   BITSET_FOREACH_SET(l, live, w->n)
      g2_interfere(w, def, l);
}

static bool
g2_webs_interfere(struct g2_webs *w, uint32_t a, uint32_t b)
{
   /* Walk the smaller web */
   if (w->count[a] > w->count[b])
      SWAP(a, b);

   uint32_t m = a;
   do {
      if (BITSET_TEST(g2_row(w, b), m))
         return true;
      m = w->next[m];
   } while (m != a);

   return false;
}

static void
g2_merge(struct g2_webs *w, uint32_t a, uint32_t b)
{
   BITSET_WORD *ra = g2_row(w, a), *rb = g2_row(w, b);

   for (unsigned i = 0; i < w->words; ++i)
      ra[i] |= rb[i];

   w->parent[b] = a;
   w->count[a] += w->count[b];
   SWAP(w->next[a], w->next[b]);
}

static uint32_t
g2_mem_id(struct g2_webs *w, bi_index idx)
{
   return (idx.type == BI_INDEX_NORMAL && idx.memory) ? w->id[idx.value] : UINT32_MAX;
}

static void
g2_build_interference(bi_context *ctx, struct g2_webs *w, BITSET_WORD *live)
{
   bi_compute_liveness_ssa(ctx);

   bi_foreach_block(ctx, block) {
      unsigned v;

      memset(live, 0, w->words * sizeof(BITSET_WORD));
      BITSET_FOREACH_SET(v, block->ssa_live_out, ctx->ssa_alloc) {
         if (w->id[v] != UINT32_MAX)
            BITSET_SET(live, w->id[v]);
      }

      bi_foreach_instr_in_block_rev(block, I) {
         if (I->op == BI_OPCODE_PHI)
            break;

         bi_foreach_dest(I, d) {
            const uint32_t def = g2_mem_id(w, I->dest[d]);

            if (def != UINT32_MAX) {
               BITSET_CLEAR(live, def);
               g2_define(w, def, live);
            }
         }

         bi_foreach_src(I, s) {
            const uint32_t use = g2_mem_id(w, I->src[s]);

            if (use != UINT32_MAX)
               BITSET_SET(live, use);
         }
      }

      /* The phis of a block are defined together, dead ones included */
      bi_foreach_phi_in_block(block, I) {
         const uint32_t def = g2_mem_id(w, I->dest[0]);

         if (def != UINT32_MAX)
            BITSET_SET(live, def);
      }

      bi_foreach_phi_in_block(block, I) {
         const uint32_t def = g2_mem_id(w, I->dest[0]);

         if (def != UINT32_MAX)
            g2_define(w, def, live);
      }
   }
}

/* A phi that reads a slot another phi of the block writes on the same edge has to go through a
 * register (g2_direct_mem_phi()). Where the webs differ, do not create such a pair by giving
 * them the same slot. */
static void
g2_avoid_edge_conflicts(bi_context *ctx, struct g2_webs *w)
{
   bi_foreach_block(ctx, block) {
      bi_foreach_predecessor(block, pred) {
         const unsigned p = bi_predecessor_index(block, *pred);

         bi_foreach_phi_in_block(block, W) {
            const uint32_t wd = g2_mem_id(w, W->dest[0]);
            if (wd == UINT32_MAX)
               continue;

            const uint32_t ws = g2_mem_id(w, W->src[p]);
            const uint32_t dst = g2_root(w, wd);
            if (ws != UINT32_MAX && g2_root(w, ws) == dst)
               continue;

            bi_foreach_phi_in_block(block, R) {
               const uint32_t rd = g2_mem_id(w, R->dest[0]);
               const uint32_t rs = g2_mem_id(w, R->src[p]);

               if (R == W || rd == UINT32_MAX || rs == UINT32_MAX)
                  continue;

               const uint32_t src = g2_root(w, rs);
               if (src != dst && src != g2_root(w, rd))
                  g2_interfere(w, src, dst);
            }
         }
      }
   }
}

static bool
g2_assign_tls_locations(struct lower_spill_ctx *lctx)
{
   bi_context *ctx = lctx->shader;
   struct g2_webs w = {0};

   bi_foreach_instr_global(ctx, I) {
      bi_foreach_ssa_dest(I, d)
         w.n += I->dest[d].memory;
   }

   if (!w.n || w.n > G2_MAX_SPILL_VALUES)
      return false;

   void *mem = ralloc_context(NULL);

   w.words = BITSET_WORDS(w.n);
   w.id = ralloc_array(mem, uint32_t, ctx->ssa_alloc);
   memset(w.id, 0xff, sizeof(uint32_t) * ctx->ssa_alloc);
   w.value = ralloc_array(mem, uint32_t, w.n);
   w.parent = ralloc_array(mem, uint32_t, w.n);
   w.next = ralloc_array(mem, uint32_t, w.n);
   w.count = ralloc_array(mem, uint32_t, w.n);
   w.adj = rzalloc_array(mem, BITSET_WORD, (size_t)w.n * w.words);

   unsigned n = 0;
   bi_foreach_instr_global(ctx, I) {
      bi_foreach_ssa_dest(I, d) {
         if (!I->dest[d].memory)
            continue;

         assert(I->op == BI_OPCODE_MEMMOV || I->op == BI_OPCODE_PHI);
         assert(w.id[I->dest[d].value] == UINT32_MAX && "Broken SSA");

         w.id[I->dest[d].value] = n;
         w.value[n] = I->dest[d].value;
         w.parent[n] = w.next[n] = n;
         w.count[n] = 1;
         ++n;
      }
   }

   g2_build_interference(ctx, &w, rzalloc_array(mem, BITSET_WORD, w.words));

   bi_foreach_block(ctx, block) {
      bi_foreach_phi_in_block(block, I) {
         const uint32_t def = g2_mem_id(&w, I->dest[0]);
         if (def == UINT32_MAX)
            continue;

         bi_foreach_src(I, s) {
            const uint32_t use = g2_mem_id(&w, I->src[s]);
            if (use == UINT32_MAX ||
                lctx->sizes[w.value[use]] != lctx->sizes[w.value[def]])
               continue;

            const uint32_t a = g2_root(&w, def), b = g2_root(&w, use);
            if (a != b && !g2_webs_interfere(&w, a, b))
               g2_merge(&w, a, b);
         }
      }
   }

   g2_avoid_edge_conflicts(ctx, &w);

   /* Webs that are never live together can have the same memory: first fit, in program order */
   BITSET_WORD *used = NULL;
   unsigned used_words = 0;

   for (unsigned i = 0; i < w.n; ++i) {
      const uint32_t root = g2_root(&w, i);
      if (lctx->tls_loc[w.value[root]] != UINT32_MAX)
         continue;

      const unsigned size = lctx->sizes[w.value[root]];
      const unsigned align = (size <= 1) ? 1 : (size == 2) ? 2 : 4;
      const unsigned slots = lctx->spill_count / 4;

      if (BITSET_WORDS(slots + 8) > used_words) {
         used_words = BITSET_WORDS(slots + 8) * 2;
         used = reralloc(mem, used, BITSET_WORD, used_words);
      }
      memset(used, 0, used_words * sizeof(BITSET_WORD));

      unsigned m;
      BITSET_FOREACH_SET(m, g2_row(&w, root), w.n) {
         const uint32_t v = w.value[g2_root(&w, m)];
         if (lctx->tls_loc[v] == UINT32_MAX)
            continue;

         for (unsigned k = 0; k < lctx->sizes[v]; ++k)
            BITSET_SET(used, lctx->tls_loc[v] / 4 + k);
      }

      unsigned at = 0;
      for (;; at += align) {
         bool fits = true;
         for (unsigned k = 0; k < size && at + k < slots; ++k)
            fits &= !BITSET_TEST(used, at + k);
         if (fits)
            break;
      }

      lctx->tls_loc[w.value[root]] = at * 4;
      lctx->spill_count = MAX2(lctx->spill_count, (at + size) * 4);
   }

   for (unsigned i = 0; i < w.n; ++i)
      lctx->tls_loc[w.value[i]] = lctx->tls_loc[w.value[g2_root(&w, i)]];

   ralloc_free(mem);
   return true;
}

/*
 * PAN_G2_SPILL_CHECK=1 (host replay only): walk the shader forwards and track which value each
 * word of spill memory holds. Every load, and every phi edge, has to find the value it names.
 * This does not use liveness, so it also catches mistakes in the interference above.
 */
static unsigned
g2_check_slots(struct lower_spill_ctx *lctx)
{
   bi_context *ctx = lctx->shader;
   const uint32_t MIXED = UINT32_MAX - 1;
   const unsigned words = lctx->spill_count / 4;
   void *mem = ralloc_context(NULL);
   uint32_t *in = ralloc_array(mem, uint32_t, (size_t)words * ctx->num_blocks);
   uint32_t *cur = ralloc_array(mem, uint32_t, words), *edge = ralloc_array(mem, uint32_t, words);
   bool *seen = rzalloc_array(mem, bool, ctx->num_blocks);
   unsigned bad = 0, checked = 0;

   memset(in, 0xff, sizeof(uint32_t) * (size_t)words * ctx->num_blocks);
   seen[bi_start_block(&ctx->blocks)->index] = true;

   /* The last round, after the states settled, reports */
   for (bool progress = true, report = false; progress || !report;) {
      report = !progress;
      progress = false;

      bi_foreach_block(ctx, block) {
         if (!seen[block->index])
            continue;

         memcpy(cur, in + (size_t)block->index * words, words * sizeof(uint32_t));

         bi_foreach_instr_in_block(block, I) {
            if (I->op != BI_OPCODE_MEMMOV)
               continue;

            if (I->src[0].memory) {
               const uint32_t v = I->src[0].value;
               for (unsigned k = 0; report && k < lctx->sizes[v]; ++k, ++checked)
                  bad += cur[lctx->tls_loc[v] / 4 + k] != v;
            } else {
               const uint32_t v = I->dest[0].value;
               for (unsigned k = 0; k < lctx->sizes[v]; ++k)
                  cur[lctx->tls_loc[v] / 4 + k] = v;
            }
         }

         bi_foreach_successor(block, succ) {
            const unsigned p = bi_predecessor_index(succ, block);

            memcpy(edge, cur, words * sizeof(uint32_t));
            bi_foreach_phi_in_block(succ, I) {
               if (!I->dest[0].memory)
                  continue;

               const uint32_t s = I->src[p].value, d = I->dest[0].value;
               for (unsigned k = 0; k < lctx->sizes[d]; ++k) {
                  if (report && I->src[p].memory) {
                     bad += cur[lctx->tls_loc[s] / 4 + k] != s;
                     checked++;
                  }
                  edge[lctx->tls_loc[d] / 4 + k] = d;
               }
            }

            uint32_t *to = in + (size_t)succ->index * words;
            for (unsigned k = 0; k < words; ++k) {
               const uint32_t v = !seen[succ->index] || to[k] == edge[k] ? edge[k] : MIXED;
               progress |= to[k] != v;
               to[k] = v;
            }
            progress |= !seen[succ->index];
            seen[succ->index] = true;
         }
      }
   }

   fprintf(stderr, "SPILL_CHECK %s words=%u checked=%u bad=%u\n", bad ? "FAIL" : "ok", words,
           checked, bad);
   ralloc_free(mem);
   return bad;
}

unsigned
bi_lower_spill(bi_context* ctx, uint32_t tls_base) {
   void* memctx = ralloc_context(NULL);

   uint32_t *sizes = rzalloc_array(memctx, uint32_t, ctx->ssa_alloc);
   uint32_t *tls_loc = ralloc_array(memctx, uint32_t, ctx->ssa_alloc);
   memset(tls_loc, 0xff, sizeof(uint32_t) * ctx->ssa_alloc);

   bi_record_sizes(ctx, sizes);

   struct lower_spill_ctx lctx = {
      .shader = ctx,
      .sizes = sizes,
      .tls_loc = tls_loc,
      .spill_count = 0,
   };

   if (ctx->arch < 15 || !pan_g2_spill() || !g2_assign_tls_locations(&lctx))
      assign_tls_locations(&lctx);

   if (getenv("PAN_G2_SPILL_CHECK"))
      g2_check_slots(&lctx);

   /* Before adding SSA values, lower phi sizes. */
   bi_foreach_instr_global_safe(ctx, I) {
      if (I->op == BI_OPCODE_PHI)
         lower_phi_size(&lctx, I);
   }

   bi_foreach_instr_global_safe(ctx, I) {
      switch (I->op) {
      case BI_OPCODE_MEMMOV:
         lower_memmov(&lctx, I, tls_base);
         break;
      case BI_OPCODE_PHI:
         lower_mem_phi(&lctx, I, tls_base);
         break;
      default:
         break;
      }
   }

   ralloc_free(memctx);

   return lctx.spill_count;
}
