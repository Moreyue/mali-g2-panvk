/* Include the real post-RA passes and construct small v15 instruction streams. */
#include "bifrost_compile.c"

enum hazard {
   NONE, READ_EXTRA, WRITE_EXTRA, LIVE_EXTRA, LIVE_BASE, PARTIAL, MMUL, GAP,
   CROSS_BLOCK, DIFFERENT_REG, LIMIT, TRUNCATED, STORE, NOT_TLS, FULL,
};

static void
check(unsigned reg, unsigned offset, unsigned count, enum hazard hazard, bool merge)
{
   bi_context *ctx = rzalloc(NULL, bi_context);
   ctx->arch = 15;
   ctx->info.work_reg_count = hazard == LIMIT ? 32 : 64;
   ctx->num_blocks = 2;
   list_inithead(&ctx->blocks);
   bi_block blocks[2] = {0};
   for (unsigned i = 0; i < 2; i++) {
      blocks[i].index = i;
      list_inithead(&blocks[i].instructions);
      list_addtail(&blocks[i].link, &ctx->blocks);
   }
   blocks[0].successors[0] = &blocks[1];
   util_dynarray_append(&blocks[1].predecessors, &blocks[0]);
   bi_builder b = bi_init_builder(ctx, bi_after_block(&blocks[0]));
   bi_instr *consumers[4] = {0};
   for (unsigned i = 0; i < count; i++) {
      if (i && hazard == CROSS_BLOCK)
         b = bi_init_builder(ctx, bi_after_block(&blocks[1]));
      bi_index dst = bi_register(reg + (i && hazard == DIFFERENT_REG));
      bi_instr *load = bi_load_tl(&b, 32, dst, offset + i * (hazard == GAP ? 8 : 4));
      if (hazard == NOT_TLS)
         load->seg = BI_SEG_WLS;
      if (hazard == TRUNCATED && i)
         break;
      bi_index rhs = !i && hazard == READ_EXTRA ? bi_register(reg + 1) : dst;
      rhs.neg = true;
      bi_index out = bi_register(!i && hazard == WRITE_EXTRA ? reg + 1 : 20 + i);
      consumers[i] = hazard == MMUL ? bi_mmul_f32_to(&b, out, dst, rhs, out)
                                    : bi_fadd_f32_to(&b, out, dst, rhs);
      if (hazard == STORE && !i)
         bi_store_tl(&b, 32, out, offset + 4);
   }
   b = bi_init_builder(ctx, bi_after_block(&blocks[1]));
   if (hazard == PARTIAL) {
      bi_index half = bi_register(reg + 1);
      half.swizzle = BI_SWIZZLE_H00;
      bi_mov_i32_to(&b, half, bi_register(16));
   }
   if (hazard == LIVE_EXTRA || hazard == LIVE_BASE || hazard == PARTIAL)
      bi_mov_i32_to(&b, bi_register(16), bi_register(reg + (hazard != LIVE_BASE)));
   if (hazard == FULL) {
      for (unsigned i = 1; i < 64; i += 2)
         bi_mov_i32_to(&b, bi_register(16), bi_register(i));
   }

   g2_merge_interleaved_fills(ctx);
   unsigned base = reg;
   unsigned loads = 0;
   bi_foreach_instr_global(ctx, I) {
      if (I->op == BI_OPCODE_LOAD_I32 || I->op == BI_OPCODE_LOAD_I64 ||
          I->op == BI_OPCODE_LOAD_I96 || I->op == BI_OPCODE_LOAD_I128) {
         loads++;
         base = I->dest[0].value;
         if (merge && (va_direct_tls_words(I) != count || base % 2 ||
                       base + count > ctx->info.work_reg_count || I->byte_offset != offset))
            abort();
         if (merge && (hazard == READ_EXTRA || hazard == WRITE_EXTRA ||
                       hazard == LIVE_EXTRA || hazard == PARTIAL) &&
             base <= reg + 1 && reg + 1 < base + count)
            abort();
      }
   }
   if (loads != (merge ? 1 : count))
      abort();
   for (unsigned i = 0; i < count && consumers[i]; i++) {
      const unsigned expected = merge ? base + i : reg + (i && hazard == DIFFERENT_REG);
      if (consumers[i]->src[0].value != expected ||
          consumers[i]->src[1].value != (!i && hazard == READ_EXTRA ? reg + 1 : expected) ||
          !consumers[i]->src[1].neg)
         abort();
   }
   util_dynarray_fini(&blocks[1].predecessors);
   ralloc_free(ctx);
}

static void
check_adjacent(unsigned reg, bool store)
{
   bi_context *ctx = rzalloc(NULL, bi_context);
   ctx->arch = 15;
   list_inithead(&ctx->blocks);
   bi_block block = {0};
   list_inithead(&block.instructions);
   list_addtail(&block.link, &ctx->blocks);
   bi_builder b = bi_init_builder(ctx, bi_after_block(&block));
   for (unsigned i = 0; i < 2; i++) {
      if (store)
         bi_store_tl(&b, 32, bi_register(reg + i), 4 * i);
      else
         bi_load_tl(&b, 32, bi_register(reg + i), 4 * i);
   }
   g2_merge_tls(ctx);
   unsigned messages = 0;
   bi_foreach_instr_in_block(&block, I) {
      if (va_direct_tls_words(I) != (reg % 2 ? 1 : 2))
         abort();
      messages++;
   }
   if (messages != (reg % 2 ? 2 : 1))
      abort();
   ralloc_free(ctx);
}

int main(void)
{
   for (unsigned reg = 4; reg <= 5; reg++) {
      check_adjacent(reg, true);
      check_adjacent(reg, false);
   }
   for (unsigned n = 2; n <= 4; n++) {
      check(4, 0, n, NONE, true);
      check(60, 16 - n * 4, n, NONE, true);
   }
   check(5, 0, 2, NONE, true);
   check(31, 0, 4, LIMIT, true);
   check(4, 0, 2, FULL, false);
   check(4, 12, 2, NONE, false);
   for (unsigned hazard = READ_EXTRA; hazard <= NOT_TLS; hazard++) {
      if (hazard != LIMIT)
         check(4, 0, 2, hazard, hazard == READ_EXTRA || hazard == WRITE_EXTRA ||
               hazard == LIVE_EXTRA || hazard == PARTIAL);
   }
   puts("v15 interleaved TLS loads passed");
}
