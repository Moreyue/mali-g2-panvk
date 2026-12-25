#include "bi_spill_ssa.c"

static void
check_conversion(bi_builder *b, bool sign, bool high)
{
   bi_index word = bi_fau(BIR_FAU_UNIFORM | 23, high);
   bi_index original = bi_temp(b->shader);
   bi_instr *I = sign ? bi_s32_to_f32_to(b, original, word)
                      : bi_u32_to_f32_to(b, original, word);
   I->round = BI_ROUND_RTN;
   if (can_remat(I, false) || !can_remat(I, true))
      abort();

   struct spill_ctx ctx = {.remat = &I, .spill_max = 1};
   bi_index dst = bi_temp(b->shader);
   bi_instr *J = remat_to(b, dst, &ctx, 0);
   if (J == I || J->op != I->op || J->round != BI_ROUND_RTN ||
       !bi_is_value_equiv(J->src[0], word) || !bi_is_value_equiv(J->dest[0], dst))
      abort();

   I->dest[0].swizzle = BI_SWIZZLE_H00;
   if (can_remat(I, true))
      abort();
   I->dest[0] = original;
   I->dest[0].memory = true;
   if (can_remat(I, true))
      abort();
   I->dest[0] = original;
   bi_index invalid[] = {bi_fau(BIR_FAU_PROGRAM_COUNTER, false),
                         bi_fau(BIR_FAU_LANE_ID, high), va_lut(5),
                         bi_get_index(word.value), bi_register(7)};
   for (unsigned i = 0; i < ARRAY_SIZE(invalid); i++) {
      I->src[0] = invalid[i];
      if (can_remat(I, true))
         abort();
   }
}

int main(void)
{
   bi_context *ctx = rzalloc(NULL, bi_context);
   ctx->arch = 15;
   list_inithead(&ctx->blocks);
   bi_block block = {0};
   list_inithead(&block.instructions);
   list_addtail(&block.link, &ctx->blocks);
   bi_builder b = bi_init_builder(ctx, bi_after_block(&block));
   for (unsigned i = 0; i < 4; i++)
      check_conversion(&b, i & 1, i & 2);
   ralloc_free(ctx);
   puts("v15 uniform conversion rematerialization passed");
}
