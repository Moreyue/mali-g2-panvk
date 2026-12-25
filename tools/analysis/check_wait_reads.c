/* Exercise post-RA scheduling with explicit pending slots and register ranges. */
#include "valhall/va_insert_flow.c"

enum test_case {
   CHAIN, ALU_ONLY, FRAGMENT, VERTEX, WAITED_SLOT, READ_PENDING, OVERWRITE_PENDING,
   READ_ALU, OVERWRITE_ALU, CLOBBER_SRC, WAIT_ON_READ, UBO, STORAGE, BARRIER,
};

static bi_instr *
sample(bi_builder *b, unsigned dst, unsigned coord)
{
   bi_instr *tex = bi_tex_single_to(
      b, bi_register(dst), bi_register(coord), bi_register(32), bi_register(34),
      false, BI_DIMENSION_2D, BI_REGISTER_FORMAT_F32, false, false,
      BI_VA_LOD_MODE_ZERO_LOD, false, BI_WRITE_MASK_RGBA, 2);
   tex->slot = 1;
   return tex;
}

static void
check(enum test_case test)
{
   bi_context *ctx = rzalloc(NULL, bi_context);
   ctx->stage = test == FRAGMENT ? MESA_SHADER_FRAGMENT :
                test == VERTEX ? MESA_SHADER_VERTEX : MESA_SHADER_COMPUTE;
   ctx->arch = 15;
   ctx->num_blocks = 1;
   list_inithead(&ctx->blocks);
   bi_block block = {0};
   list_inithead(&block.instructions);
   list_addtail(&block.link, &ctx->blocks);
   block.scoreboard_in.write[0] = BITFIELD64_BIT(4) | BITFIELD64_BIT(7);
   bi_builder b = bi_init_builder(ctx, bi_after_block(&block));
   bi_instr *alu = bi_fadd_f32_to(&b, bi_register(10), bi_register(4), bi_register(14));
   alu->flow = 1;
   bi_instr *first;
   if (test == BARRIER) {
      first = bi_barrier(&b);
   } else if (test == UBO || test == STORAGE) {
      first = bi_load_i32_to(&b, bi_register(16), bi_register(28), bi_register(30),
                             test == UBO ? BI_SEG_UBO : BI_SEG_WLS, 0);
      first->slot = 1;
   } else {
      unsigned dst = test == OVERWRITE_PENDING ? 6 :
                     test == OVERWRITE_ALU ? 8 : test == CLOBBER_SRC ? 12 : 16;
      unsigned coord = test == READ_PENDING ? 6 : test == READ_ALU ? 10 : 28;
      first = sample(&b, dst, coord);
      if (test == WAITED_SLOT)
         first->slot = 0;
      if (test == WAIT_ON_READ)
         first->flow = 4;
   }
   bi_instr *second = sample(&b, 20, 30);
   bi_instr *use = bi_fadd_f32_to(&b, bi_register(24), bi_register(16), bi_register(20));
   use->flow = 2;
   bi_instr *blocked = sample(&b, 36, 16);
   g2_fill_waits(ctx, test != ALU_ONLY, false);

   const bool both = test == CHAIN || test == UBO;
   const bool any = both || test == FRAGMENT || test == VERTEX;
   bi_instr *expected[] = {any ? first : alu, both ? second : any ? alu : first,
                           both ? alu : second, use, blocked};
   unsigned i = 0;
   bi_foreach_instr_in_block(&block, I) {
      if (i >= ARRAY_SIZE(expected) || I != expected[i++]) {
         fprintf(stderr, "unexpected order in case %u at %u\n", test, i);
         abort();
      }
   }
   if (i != ARRAY_SIZE(expected) || alu->flow != 1 || use->flow != 2)
      abort();
   ralloc_free(ctx);
}

enum motion_case {
   INDEPENDENT, LEGACY, LATER_SLOT, LATER_OVERWRITE, TEX_RESULT, TEX_INPUT,
   ALU_RESULT, ALU_INPUT, CURRENT_SLOT, STOP_BARRIER, STOP_STORE, OWN_WAIT,
};

static void
check_motion(enum motion_case test)
{
   bi_context *ctx = rzalloc(NULL, bi_context);
   ctx->stage = MESA_SHADER_COMPUTE;
   ctx->arch = 15;
   ctx->num_blocks = 1;
   list_inithead(&ctx->blocks);
   bi_block block = {0};
   list_inithead(&block.instructions);
   list_addtail(&block.link, &ctx->blocks);
   block.scoreboard_in.write[0] = BITFIELD64_BIT(4) | BITFIELD64_BIT(5);
   block.scoreboard_in.write[2] = BITFIELD64_BIT(6) | BITFIELD64_BIT(7);
   bi_builder b = bi_init_builder(ctx, bi_after_block(&block));
   bi_instr *first = bi_fadd_f32_to(&b, bi_register(10), bi_register(4), bi_register(14));
   first->flow = 1;
   bi_instr *tex = sample(&b, 16, 28);
   bi_instr *later = bi_fadd_f32_to(&b, bi_register(20), bi_register(6), bi_register(24));
   unsigned later_wait = test == TEX_RESULT ? 6 : 4;
   later->flow = later_wait;
   bi_instr *stop = NULL;
   if (test == STOP_BARRIER)
      stop = bi_barrier(&b);
   if (test == STOP_STORE)
      stop = bi_store_i32(&b, bi_register(36), bi_register(38), bi_register(40), BI_SEG_WLS, 0);
   unsigned src = test == LATER_SLOT ? 7 : test == TEX_RESULT ? 19 :
                  test == ALU_RESULT ? 20 : test == CURRENT_SLOT ? 5 : 42;
   unsigned dst = test == LATER_OVERWRITE ? 7 : test == TEX_INPUT ? 29 :
                  test == ALU_INPUT ? 24 : 44;
   bi_instr *candidate = bi_fadd_f32_to(&b, bi_register(dst), bi_register(src), bi_register(46));
   candidate->flow = test == OWN_WAIT ? 2 : 0;
   g2_fill_waits(ctx, false, test != LEGACY);

   bool before_first = test == INDEPENDENT;
   bool before_later = test == LEGACY || test == TEX_INPUT || test == CURRENT_SLOT;
   bi_instr *expected[5];
   unsigned count = 0;
   if (before_first)
      expected[count++] = candidate;
   expected[count++] = first;
   expected[count++] = tex;
   if (before_later)
      expected[count++] = candidate;
   expected[count++] = later;
   if (stop)
      expected[count++] = stop;
   if (!before_first && !before_later)
      expected[count++] = candidate;
   unsigned i = 0;
   bi_foreach_instr_in_block(&block, I) {
      if (i >= count || I != expected[i++]) {
         fprintf(stderr, "unexpected ALU motion in case %u at %u\n", test, i);
         abort();
      }
   }
   if (i != count || first->flow != 1 || later->flow != later_wait || tex->flow ||
       candidate->flow != (test == OWN_WAIT ? 2 : 0))
      abort();
   ralloc_free(ctx);
}

int main(void)
{
   for (unsigned i = CHAIN; i <= BARRIER; ++i)
      check(i);
   for (unsigned i = INDEPENDENT; i <= OWN_WAIT; ++i)
      check_motion(i);
   puts("v15 independent compute, vertex and fragment read scheduling passed");
}
