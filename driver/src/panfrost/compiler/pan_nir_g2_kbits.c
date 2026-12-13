/*
 * Copyright (C) 2026 Mali G2 fork contributors
 * SPDX-License-Identifier: MIT
 */

#include "pan_compiler.h"
#include "pan_nir.h"
#include "nir_builder.h"

/* PAN_G2_KBITS: integer values whose bits are all known at compile time become constants.
 *
 * Shaders translated from Switch code index a uniform block of vec4 rows with a byte offset
 * and write the access out in full: row min(off >> 4, last) and column (off >> 2) & 3, put
 * back together as (row << 4) + (column << 2). The offset is usually (i << 6) + 720, the
 * start of an array element plus a member, so the column is a constant; constant folding
 * does not see that, because the offset as a whole is not one. Tracking the low bits does:
 * a left shift makes them zero, adding a constant to that gives the constant's low bits,
 * and a right shift followed by a mask that stays inside them reads a constant. The vendor
 * compiler emits the row part and a constant.
 *
 * Only the low bits are tracked, as a count and a value, through shifts, adds, multiplies
 * and bitwise operators. A result with all 32 bits known replaces the instruction; adding
 * or or-ing a zero found this way forwards the other operand. Exact for every input. */
struct g2_kbits {
   uint8_t n;  /* number of low bits known */
   uint32_t v; /* their value, bits above n are zero */
};

static inline uint32_t
g2_kbits_mask(unsigned n)
{
   return n >= 32 ? ~0u : (1u << n) - 1;
}

static inline struct g2_kbits
g2_kbits_make(unsigned n, uint32_t v)
{
   n = MIN2(n, 32);
   return (struct g2_kbits){n, v & g2_kbits_mask(n)};
}

/* Bits of a known value above its count that a bitwise operator fixes: zeros of an AND
 * mask, ones of an OR mask. */
static unsigned
g2_kbits_extend(unsigned n, uint32_t fixed)
{
   while (n < 32 && (fixed & (1u << n)))
      n++;
   return n;
}

static struct g2_kbits
g2_kbits_of(nir_scalar s, unsigned depth)
{
   const struct g2_kbits none = {0, 0};

   if (s.def->bit_size != 32)
      return none;
   if (nir_scalar_is_const(s))
      return g2_kbits_make(32, nir_scalar_as_uint(s));
   if (!depth || !nir_scalar_is_alu(s))
      return none;

   const nir_op op = nir_scalar_alu_op(s);
   switch (op) {
   case nir_op_ishl:
   case nir_op_ushr: {
      nir_scalar count = nir_scalar_chase_alu_src(s, 1);
      if (!nir_scalar_is_const(count))
         return none;
      const unsigned c = nir_scalar_as_uint(count) & 31;
      const struct g2_kbits a = g2_kbits_of(nir_scalar_chase_alu_src(s, 0), depth - 1);
      if (op == nir_op_ishl)
         return g2_kbits_make(a.n + c, a.v << c);
      return a.n > c ? g2_kbits_make(a.n - c, a.v >> c) : none;
   }
   case nir_op_iadd:
   case nir_op_isub:
   case nir_op_imul:
   case nir_op_iand:
   case nir_op_ior:
   case nir_op_ixor: {
      const struct g2_kbits a = g2_kbits_of(nir_scalar_chase_alu_src(s, 0), depth - 1);
      const struct g2_kbits b = g2_kbits_of(nir_scalar_chase_alu_src(s, 1), depth - 1);
      unsigned n = MIN2(a.n, b.n);

      switch (op) {
      case nir_op_iadd:
         return g2_kbits_make(n, a.v + b.v);
      case nir_op_isub:
         return g2_kbits_make(n, a.v - b.v);
      case nir_op_imul:
         /* Trailing zeros of one factor shift the other's unknown bits up. */
         if (a.n)
            n = MAX2(n, MIN2(b.n + (a.v ? (unsigned)ffs(a.v) - 1 : a.n), a.n));
         if (b.n)
            n = MAX2(n, MIN2(a.n + (b.v ? (unsigned)ffs(b.v) - 1 : b.n), b.n));
         return g2_kbits_make(n, a.v * b.v);
      case nir_op_iand:
         if (a.n == 32)
            n = g2_kbits_extend(b.n, ~a.v);
         else if (b.n == 32)
            n = g2_kbits_extend(a.n, ~b.v);
         return g2_kbits_make(n, a.v & b.v);
      case nir_op_ior:
         if (a.n == 32)
            n = g2_kbits_extend(b.n, a.v);
         else if (b.n == 32)
            n = g2_kbits_extend(a.n, b.v);
         return g2_kbits_make(n, (a.v | b.v) | (a.n == 32 ? a.v : 0) | (b.n == 32 ? b.v : 0));
      default:
         return g2_kbits_make(n, a.v ^ b.v);
      }
   }
   default:
      return none;
   }
}

/* Bit 1 of PAN_G2_KBITS: (y + C) >> c with the low c bits of y known reads the same bits as
 * (y + C') >> c, where C' clears what the low c bits of the sum would be: the c low bits of
 * y + C' are zero, adding the rest cannot carry past them, and 2^32 is a multiple of 2^c, so
 * the result is the same for every y, logical or arithmetic shift. The accesses to one vec4
 * row of a uniform block, (i << 6) + 720, + 724, + 728, + 732, then shift the same sum and CSE
 * computes the row once instead of four times. */
static bool
g2_kbits_align_shift(nir_builder *b, nir_alu_instr *alu)
{
   if ((alu->op != nir_op_ushr && alu->op != nir_op_ishr) ||
       alu->def.num_components != 1 || alu->def.bit_size != 32)
      return false;

   const nir_scalar s = nir_get_scalar(&alu->def, 0);
   const nir_scalar count = nir_scalar_chase_alu_src(s, 1);
   const nir_scalar sum = nir_scalar_chase_alu_src(s, 0);
   if (!nir_scalar_is_const(count) || !nir_scalar_is_alu(sum) ||
       nir_scalar_alu_op(sum) != nir_op_iadd || sum.def->bit_size != 32)
      return false;
   const unsigned c = nir_scalar_as_uint(count) & 31;
   if (!c)
      return false;

   for (unsigned i = 0; i < 2; i++) {
      const nir_scalar k = nir_scalar_chase_alu_src(sum, i);
      const nir_scalar y = nir_scalar_chase_alu_src(sum, !i);
      if (!nir_scalar_is_const(k) || nir_scalar_is_const(y))
         continue;
      const struct g2_kbits ky = g2_kbits_of(y, 8);
      if (ky.n < c)
         continue;
      const uint32_t C = nir_scalar_as_uint(k);
      const uint32_t low = (ky.v + C) & g2_kbits_mask(c);
      if (!low)
         return false;
      b->cursor = nir_before_instr(&alu->instr);
      nir_def *aligned = nir_iadd_imm(b, nir_mov_scalar(b, y), C - low);
      nir_def *shifted = alu->op == nir_op_ushr ? nir_ushr_imm(b, aligned, c)
                                                : nir_ishr_imm(b, aligned, c);
      nir_def_replace(&alu->def, shifted);
      return true;
   }
   return false;
}

static bool
g2_kbits_instr(nir_builder *b, nir_alu_instr *alu)
{
   if ((pan_g2_kbits() & 2) && g2_kbits_align_shift(b, alu))
      return true;
   if (alu->def.num_components != 1 || alu->def.bit_size != 32)
      return false;

   switch (alu->op) {
   case nir_op_ishl:
   case nir_op_ushr:
   case nir_op_iadd:
   case nir_op_isub:
   case nir_op_imul:
   case nir_op_iand:
   case nir_op_ior:
   case nir_op_ixor:
      break;
   default:
      return false;
   }

   const nir_scalar s = nir_get_scalar(&alu->def, 0);
   const struct g2_kbits k = g2_kbits_of(s, 8);

   b->cursor = nir_before_instr(&alu->instr);
   if (k.n == 32) {
      /* Operands that are constants already are left to constant folding. */
      if (nir_scalar_is_const(nir_scalar_chase_alu_src(s, 0)) &&
          nir_scalar_is_const(nir_scalar_chase_alu_src(s, 1)))
         return false;
      nir_def_replace(&alu->def, nir_imm_int(b, k.v));
      return true;
   }

   if (alu->op != nir_op_iadd && alu->op != nir_op_ior && alu->op != nir_op_ixor)
      return false;

   for (unsigned i = 0; i < 2; i++) {
      const nir_scalar other = nir_scalar_chase_alu_src(s, !i);
      const nir_scalar src = nir_scalar_chase_alu_src(s, i);
      if (nir_scalar_is_const(src))
         continue;
      const struct g2_kbits ks = g2_kbits_of(src, 8);
      if (ks.n == 32 && ks.v == 0) {
         nir_def_replace(&alu->def, nir_mov_scalar(b, other));
         return true;
      }
   }
   return false;
}

bool
pan_nir_g2_kbits(nir_shader *shader)
{
   bool progress = false;

   nir_foreach_function_impl(impl, shader) {
      nir_builder b = nir_builder_create(impl);
      bool impl_progress = false;

      nir_foreach_block(block, impl) {
         nir_foreach_instr_safe(instr, block) {
            if (instr->type == nir_instr_type_alu)
               impl_progress |= g2_kbits_instr(&b, nir_instr_as_alu(instr));
         }
      }
      progress |= nir_progress(impl_progress, impl, nir_metadata_control_flow);
   }
   return progress;
}
