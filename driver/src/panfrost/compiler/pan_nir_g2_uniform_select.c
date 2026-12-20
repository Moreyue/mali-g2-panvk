/*
 * Copyright (C) 2026 Mali G2 fork contributors
 * SPDX-License-Identifier: MIT
 */

#include "util/u_debug.h"
#include "util/u_dynarray.h"
#include "nir_builder.h"
#include "pan_compiler.h"
#include "pan_nir.h"

/* PAN_G2_UNIFORM_SELECT=N (v15, 0 = off): work that only feeds selects on a uniform condition
 * moves into a branch on that condition, when that saves at least N instructions.
 *
 * Shaders translated from Xbox 360 code decode every texture sample the way the fetch constant
 * says, for each of the four channels:
 *
 *    mode = (word >> (2 * channel)) & 3;
 *    v = mode == 3 ? gamma(x) : mode == 2 ? x * 2 - 1 : x;
 *
 * word is the same for the whole draw, but the translator writes selects, not branches, so every
 * invocation works out gamma() (13 instructions) for every channel of every texture and throws
 * nearly all of it away: 470 of the 1250 instructions of a typical Lost Odyssey material.
 * PAN_G2_UNIFORM_IF only keeps branches the shader already has.
 *
 * Selects whose conditions test other fields of the same uniform word for the same values share
 * one branch, on "any of them may match", which is one test of the whole word. The four channels
 * above become
 *
 *    if (word & 0xaa) {
 *       o0 = mode0 == 2 ? x0 * 2 - 1 : x0; ...
 *       if (word & (word >> 1) & 0x55) { v0 = mode0 == 3 ? gamma(x0) : o0; ... }
 *       else { v0 = o0; ... }
 *    } else { v0 = x0; ... }
 *
 * "Any of them" is only worth testing when each is a rare case, so a shared branch needs tests for
 * equality; a swizzle's "field < 4" is nearly always true. Nothing is executed that was not
 * before, so this is exact. */
DEBUG_GET_ONCE_NUM_OPTION(g2_uniform_select, "PAN_G2_UNIFORM_SELECT", 0)

unsigned
pan_g2_uniform_select(void)
{
   return debug_get_option_g2_uniform_select();
}

/* Most selects that share a branch, and most nested selects on one field */
#define USEL_MAX   16
#define USEL_CHAIN 3
/* A select that leaves out this much on its own only shares its branch with selects on the same
 * condition */
#define USEL_SOLO 32
/* What a branch costs, in instructions */
#define USEL_BRANCH 4

enum {
   USEL_DONE = 1,   /* looked at already, stays */
   USEL_MEMBER = 2, /* select of the group being looked at */
   USEL_INSIDE = 4, /* only used by the group */
   USEL_RESULT = 8, /* what the branch gives, or a select among that */
   USEL_FIXED = 16, /* is where it has to be, see usel_gather */
};

/* What a condition tests. With bits set, whether bits [shift, shift + bits) of root equal value
 * (differ from it, with nir_op_ine). Without, the comparison op with value on something computed
 * from root, or with nir_op_mov root itself. */
struct usel_key {
   nir_op op;
   uint64_t value;
   nir_scalar root;
   uint8_t shift, bits;
};

/* sel[0] = c0 ? h0 : sel[1], sel[1] = c1 ? h1 : sel[2], ... all on the same field */
struct usel_chain {
   nir_alu_instr *sel[USEL_CHAIN];
   unsigned depth;
   struct usel_key key[USEL_CHAIN];
};

struct usel {
   nir_block *block;
   /* by def index: uses that are inside so far */
   unsigned *inside_uses;
   /* instructions with USEL_INSIDE, and all defs with a count */
   struct util_dynarray inside, touched;
   struct usel_chain chain[USEL_MAX];
   unsigned num;
   /* Which operand of the selects is computed inside: 1 (condition true) or 2 */
   unsigned side;
   bool progress;
};

static nir_scalar
usel_cond(const nir_alu_instr *sel)
{
   return nir_scalar_chase_movs(nir_get_scalar(sel->src[0].src.ssa, sel->src[0].swizzle[0]));
}

/* x = (root >> shift) & (2^bits - 1) */
static bool
usel_field(nir_scalar x, struct usel_key *key)
{
   if (x.def->bit_size != 32 || !nir_scalar_is_alu(x))
      return false;

   if (nir_scalar_alu_op(x) == nir_op_ubfe) {
      nir_scalar s = nir_scalar_chase_alu_src(x, 1), n = nir_scalar_chase_alu_src(x, 2);
      if (!nir_scalar_is_const(s) || !nir_scalar_is_const(n))
         return false;
      key->root = nir_scalar_chase_alu_src(x, 0);
      key->shift = nir_scalar_as_uint(s) & 31;
      key->bits = nir_scalar_as_uint(n) & 31;
      return key->bits && key->shift + key->bits <= 32;
   }
   if (nir_scalar_alu_op(x) != nir_op_iand)
      return false;

   for (unsigned i = 0; i < 2; ++i) {
      nir_scalar m = nir_scalar_chase_alu_src(x, i), y = nir_scalar_chase_alu_src(x, 1 - i);
      if (!nir_scalar_is_const(m))
         continue;

      const uint32_t mask = nir_scalar_as_uint(m);
      if (!mask || mask == UINT32_MAX || (mask & (mask + 1)))
         return false;

      key->root = y;
      key->shift = 0;
      key->bits = util_bitcount(mask);
      if (nir_scalar_is_alu(y) && nir_scalar_alu_op(y) == nir_op_ushr) {
         nir_scalar s = nir_scalar_chase_alu_src(y, 1);
         if (nir_scalar_is_const(s)) {
            key->root = nir_scalar_chase_alu_src(y, 0);
            key->shift = nir_scalar_as_uint(s) & 31;
         }
      }
      return key->shift + key->bits <= 32;
   }
   return false;
}

static struct usel_key
usel_get_key(const nir_alu_instr *sel)
{
   nir_scalar s = usel_cond(sel);
   struct usel_key key = {.op = nir_op_mov, .root = s};

   if (!nir_scalar_is_alu(s))
      return key;

   const nir_op op = nir_scalar_alu_op(s);
   if (nir_op_infos[op].output_type != nir_type_bool1 || nir_op_infos[op].num_inputs != 2 ||
       nir_alu_type_get_base_type(nir_op_infos[op].input_types[0]) == nir_type_bool ||
       nir_op_infos[op].input_sizes[0] || nir_op_infos[op].input_sizes[1])
      return key;

   nir_scalar x = nir_scalar_chase_alu_src(s, 0), c = nir_scalar_chase_alu_src(s, 1);
   if (!nir_scalar_is_const(c) || nir_scalar_is_const(x))
      return key;

   key.op = op;
   key.value = nir_scalar_as_uint(c);
   if ((op == nir_op_ieq || op == nir_op_ine) && usel_field(x, &key) &&
       key.value < BITFIELD64_BIT(key.bits))
      return key;
   key.shift = key.bits = 0;

   /* The first thing it is made of that is not itself computed */
   for (unsigned depth = 0; depth < 8 && nir_scalar_is_alu(x); ++depth) {
      const nir_op_info *info = &nir_op_infos[nir_scalar_alu_op(x)];
      nir_scalar next = {NULL, 0};

      for (unsigned i = 0; i < info->num_inputs && !next.def; ++i) {
         if (info->input_sizes[i])
            break;
         nir_scalar src = nir_scalar_chase_alu_src(x, i);
         if (!nir_scalar_is_const(src))
            next = src;
      }
      if (!next.def)
         break;
      x = next;
   }
   key.root = x;
   return key;
}

static unsigned
usel_num_uses(nir_def *def)
{
   unsigned n = 0;
   nir_foreach_use_including_if(src, def)
      ++n;
   return n;
}

static bool
usel_candidate(const nir_instr *instr)
{
   if (instr->type != nir_instr_type_alu || (instr->pass_flags & USEL_DONE))
      return false;

   const nir_alu_instr *alu = nir_instr_as_alu(instr);
   return alu->op == nir_op_bcsel && alu->def.num_components == 1 &&
          !alu->src[0].src.ssa->divergent &&
          nir_def_instr(alu->src[0].src.ssa)->type != nir_instr_type_load_const;
}

/* Whether inner tests the same field as outer for a value that has bits in common with it, so
 * that one test of these bits covers both */
static bool
usel_nests(const struct usel_key *outer, const struct usel_key *inner, uint64_t common)
{
   return outer->bits && outer->op == nir_op_ieq && inner->op == nir_op_ieq &&
          inner->bits == outer->bits && inner->shift == outer->shift &&
          nir_scalar_equal(inner->root, outer->root) && (common & inner->value);
}

/* sel and the selects that it passes on when its condition is false */
static void
usel_get_chain(nir_alu_instr *sel, unsigned side, struct usel_chain *chain)
{
   chain->sel[0] = sel;
   chain->key[0] = usel_get_key(sel);
   chain->depth = 1;

   uint64_t common = chain->key[0].value;

   while (side == 1 && chain->depth < USEL_CHAIN) {
      nir_def *def = chain->sel[chain->depth - 1]->src[2].src.ssa;
      nir_instr *instr = nir_def_instr(def);

      if (instr->block != sel->instr.block || !usel_candidate(instr) || usel_num_uses(def) != 1)
         return;

      const struct usel_key key = usel_get_key(nir_instr_as_alu(instr));
      if (!usel_nests(&chain->key[0], &key, common))
         return;

      common &= key.value;
      chain->sel[chain->depth] = nir_instr_as_alu(instr);
      chain->key[chain->depth++] = key;
   }
}

/* Whether sel belongs to the chain of a select that has not been looked at yet */
static bool
usel_is_inner(nir_alu_instr *sel)
{
   if (usel_num_uses(&sel->def) != 1)
      return false;

   nir_foreach_use(src, &sel->def) {
      nir_instr *user = nir_src_use_instr(src);
      if (user->block != sel->instr.block || !usel_candidate(user))
         return false;

      nir_alu_instr *outer = nir_instr_as_alu(user);
      const struct usel_key k0 = usel_get_key(outer), k1 = usel_get_key(sel);
      return src == &outer->src[2].src && usel_nests(&k0, &k1, k0.value);
   }
   return false;
}

static nir_alu_instr *
usel_last(const struct usel_chain *c)
{
   return c->sel[c->depth - 1];
}

/* One use of def is inside the branch. Once all are, so is what computes it. Blocks of one level
 * all run or none does, so it may come from an earlier one, too. */
static void
usel_ref(struct usel *s, nir_def *def)
{
   nir_instr *instr = nir_def_instr(def);

   if (instr->type != nir_instr_type_alu ||
       instr->block->cf_node.parent != s->block->cf_node.parent ||
       (instr->pass_flags & (USEL_MEMBER | USEL_FIXED)))
      return;

   if (!s->inside_uses[def->index]++)
      util_dynarray_append(&s->touched, def);
   if (s->inside_uses[def->index] < usel_num_uses(def))
      return;

   nir_alu_instr *alu = nir_instr_as_alu(instr);
   instr->pass_flags |= USEL_INSIDE;
   util_dynarray_append(&s->inside, instr);
   for (unsigned i = 0; i < nir_op_infos[alu->op].num_inputs; ++i)
      usel_ref(s, alu->src[i].src.ssa);
}

/* Free on Valhall or not there at all in the end */
static bool
usel_is_free(const nir_instr *instr)
{
   switch (nir_instr_as_alu(instr)->op) {
   case nir_op_mov:
   case nir_op_fneg:
   case nir_op_fabs:
   case nir_op_fsat:
      return true;
   default:
      return nir_op_is_vec(nir_instr_as_alu(instr)->op);
   }
}

/* Number of instructions that only chains [first, first + num) need; marks them USEL_INSIDE */
static unsigned
usel_mark_inside(struct usel *s, unsigned first, unsigned num)
{
   util_dynarray_clear(&s->inside);
   util_dynarray_clear(&s->touched);
   for (unsigned i = first; i < first + num; ++i) {
      for (unsigned j = 0; j < s->chain[i].depth; ++j)
         usel_ref(s, s->chain[i].sel[j]->src[s->side].src.ssa);
   }
   util_dynarray_foreach(&s->touched, nir_def *, def)
      s->inside_uses[(*def)->index] = 0;

   unsigned n = 0;
   util_dynarray_foreach(&s->inside, nir_instr *, instr)
      n += !usel_is_free(*instr);
   return n;
}

static void
usel_clear_inside(struct usel *s)
{
   util_dynarray_foreach(&s->inside, nir_instr *, instr)
      (*instr)->pass_flags &= ~USEL_INSIDE;
}

static void
usel_set_member(struct usel_chain *c, bool member)
{
   for (unsigned j = 0; j < c->depth; ++j) {
      if (member)
         c->sel[j]->instr.pass_flags |= USEL_MEMBER;
      else
         c->sel[j]->instr.pass_flags &= ~USEL_MEMBER;
   }
}

/* Whether def is there before the instruction numbered at, or can be. at dominates all that use def,
 * so what comes earlier in the program and is used there dominates at, too. */
static bool
usel_can_hoist(nir_def *def, unsigned at, unsigned *budget)
{
   nir_instr *instr = nir_def_instr(def);

   if (instr->index < at)
      return true;
   if (instr->type == nir_instr_type_load_const || instr->type == nir_instr_type_undef)
      return true;
   if (instr->type != nir_instr_type_alu || (instr->pass_flags & (USEL_MEMBER | USEL_INSIDE)) ||
       !*budget)
      return false;

   --*budget;
   nir_alu_instr *alu = nir_instr_as_alu(instr);
   for (unsigned i = 0; i < nir_op_infos[alu->op].num_inputs; ++i) {
      if (!usel_can_hoist(alu->src[i].src.ssa, at, budget))
         return false;
   }
   return true;
}

static void
usel_hoist(nir_def *def, unsigned at, nir_cursor *cursor)
{
   nir_instr *instr = nir_def_instr(def);

   if (instr->index < at)
      return;

   if (instr->type == nir_instr_type_alu) {
      nir_alu_instr *alu = nir_instr_as_alu(instr);
      for (unsigned i = 0; i < nir_op_infos[alu->op].num_inputs; ++i)
         usel_hoist(alu->src[i].src.ssa, at, cursor);
   }
   nir_instr_move(*cursor, instr);
   *cursor = nir_after_instr(instr);
   instr->index = 0;
}

static int
usel_cmp_index(const void *a, const void *b)
{
   const nir_instr *x = *(nir_instr *const *)a, *y = *(nir_instr *const *)b;
   return (x->index > y->index) - (x->index < y->index);
}

/* Whether the side of the selects that is computed inside is the rare one */
static bool
usel_is_rare(const struct usel_key *key, unsigned side)
{
   return side == 1 ? key->op == nir_op_ieq || key->op == nir_op_feq
                    : key->op == nir_op_ine || key->op == nir_op_fneu;
}

static bool
usel_same_cond(const struct usel_chain *a, const struct usel_chain *b)
{
   return a->depth == 1 && b->depth == 1 &&
          nir_scalar_equal(usel_cond(a->sel[0]), usel_cond(b->sel[0]));
}

static bool
usel_all_same(const struct usel *s)
{
   for (unsigned i = 1; i < s->num; ++i) {
      if (!usel_same_cond(&s->chain[0], &s->chain[i]))
         return false;
   }
   return s->chain[0].depth == 1;
}

/* Whether "a field may match" is tested on the word as a whole */
static bool
usel_is_word_test(const struct usel *s)
{
   const struct usel_chain *c = &s->chain[0];

   return !usel_all_same(s) && c->key[0].bits && c->key[0].bits <= 3 && (s->num >= 2 || c->depth >= 2) &&
          usel_is_rare(&c->key[0], s->side);
}

/* Whether c can share the branch of chain 0 */
static bool
usel_matches(const struct usel *s, const struct usel_chain *c)
{
   const struct usel_chain *c0 = &s->chain[0];

   if (c->depth != c0->depth)
      return false;

   for (unsigned j = 0; j < c->depth; ++j) {
      const struct usel_key *a = &c0->key[j], *b = &c->key[j];

      if (a->op != b->op || a->value != b->value || a->bits != b->bits ||
          !nir_scalar_equal(a->root, b->root))
         return false;
      if (!usel_is_rare(a, s->side) &&
          !nir_scalar_equal(usel_cond(c0->sel[j]), usel_cond(c->sel[j])))
         return false;
   }
   return true;
}

/* Collects the selects that can share a branch right before first, or before the innermost one
 * of its chain. Returns whether that is worth it; the group is marked then. */
static bool
usel_find_group(struct usel *s, nir_alu_instr *first, unsigned side, unsigned min)
{
   unsigned budget;

   s->side = side;
   s->num = 1;
   usel_get_chain(first, side, &s->chain[0]);

   /* The innermost select is the first in the block. */
   const unsigned at = usel_last(&s->chain[0])->instr.index, other = 3 - side;
   const unsigned solo = usel_mark_inside(s, 0, 1);
   usel_clear_inside(s);
   if (!solo)
      return false;

   for (unsigned j = 0; j < s->chain[0].depth; ++j) {
      budget = 32;
      if (!usel_can_hoist(s->chain[0].sel[j]->src[0].src.ssa, at, &budget))
         return false;
   }
   usel_set_member(&s->chain[0], true);

   for (nir_instr *instr = nir_instr_next(&first->instr);
        instr && s->num < USEL_MAX; instr = nir_instr_next(instr)) {
      if (!usel_candidate(instr))
         continue;

      struct usel_chain *c = &s->chain[s->num];
      usel_get_chain(nir_instr_as_alu(instr), side, c);
      if (!usel_matches(s, c))
         continue;

      const unsigned size = usel_mark_inside(s, s->num, 1);
      usel_clear_inside(s);
      if (!size || (MAX2(solo, size) >= USEL_SOLO && !usel_same_cond(&s->chain[0], c)))
         continue;

      bool ok = true;
      for (unsigned j = 0; ok && j < c->depth; ++j) {
         budget = 32;
         ok = usel_can_hoist(c->sel[j]->src[0].src.ssa, at, &budget);
      }
      budget = 32;
      if (!ok || !usel_can_hoist(usel_last(c)->src[other].src.ssa, at, &budget))
         continue;

      usel_set_member(c, true);
      ++s->num;
   }

   const unsigned inside = usel_mark_inside(s, 0, s->num), n = s->num * s->chain[0].depth;

   /* The selects themselves go as well, and with a word test what extracts the fields. */
   bool ok = usel_is_word_test(s) ? inside + n + s->num >= min + USEL_BRANCH + 2
                                  : inside + 1 >= min + USEL_BRANCH + s->num;

   util_dynarray_foreach(&s->inside, nir_instr *, instr) {
      nir_alu_instr *alu = nir_instr_as_alu(*instr);

      for (unsigned i = 0; ok && i < nir_op_infos[alu->op].num_inputs; ++i) {
         budget = 64;
         ok = (nir_def_instr(alu->src[i].src.ssa)->pass_flags & USEL_INSIDE) ||
              usel_can_hoist(alu->src[i].src.ssa, at, &budget);
      }
   }
   if (ok)
      return true;

   usel_clear_inside(s);
   for (unsigned i = 0; i < s->num; ++i)
      usel_set_member(&s->chain[i], false);
   return false;
}

/* True if any of the fields the group tests has one of the values it tests for. May be true
 * without: only the bits all these values have set are looked at. */
static nir_def *
usel_word_test(nir_builder *b, const struct usel *s)
{
   const struct usel_chain *c = &s->chain[0];
   nir_def *word = nir_mov_scalar(b, c->key[0].root), *all = NULL;
   uint32_t mask = 0, common = c->key[0].value;

   for (unsigned j = 1; j < c->depth; ++j)
      common &= c->key[j].value;
   for (unsigned i = 0; i < s->num; ++i)
      mask |= BITFIELD_BIT(s->chain[i].key[0].shift);

   if (util_is_power_of_two_nonzero(common))
      return nir_ine_imm(b, nir_iand_imm(b, word, mask << (ffs(common) - 1)), 0);

   for (unsigned i = c->key[0].bits; i-- > 0;) {
      if (common && !(common & BITFIELD_BIT(i)))
         continue;

      nir_def *bit = i ? nir_ushr_imm(b, word, i) : word;
      if (!common)
         bit = nir_inot(b, bit);
      all = all ? nir_iand(b, all, bit) : bit;
   }
   return nir_ine_imm(b, nir_iand_imm(b, all, mask), 0);
}

static bool
usel_used_elsewhere(nir_def *def)
{
   nir_foreach_use_including_if(src, def) {
      if (nir_src_is_if(src) || !(nir_src_use_instr(src)->pass_flags & USEL_RESULT))
         return true;
   }
   return false;
}

/* Whether sel picks one of the results, or something uniform, and can be right behind them */
static bool
usel_picks_result(const nir_alu_instr *sel, unsigned at)
{
   unsigned budget = 32;
   bool any = false;

   if (sel->op != nir_op_bcsel || sel->def.num_components != 1)
      return false;

   for (unsigned i = 0; i < 3; ++i) {
      nir_def *src = sel->src[i].src.ssa;

      if (i && (nir_def_instr(src)->pass_flags & USEL_RESULT))
         any = true;
      else if (src->divergent || !usel_can_hoist(src, at, &budget))
         return false;
   }
   return any;
}

/* The selects that pick from the results of a branch (the swizzle of a fetch constant) belong right
 * behind it. Where they are, at the first use and often in another branch, all results would stay
 * live across the branches that follow, and the scheduler only moves instructions in a block. */
static void
usel_gather(struct usel *s, nir_def *const *phi)
{
   nir_cursor cursor = nir_after_phis(s->block);
   unsigned results = 0;

   /* At the end of the block there is nothing between the results and their uses. */
   if (cursor.option != nir_cursor_before_instr)
      return;
   const unsigned at = cursor.instr->index;

   util_dynarray_clear(&s->inside);
   for (unsigned i = 0; i < s->num; ++i)
      nir_def_instr(phi[i])->pass_flags |= USEL_RESULT;

   for (nir_block *block = s->block; block; block = nir_block_cf_tree_next(block)) {
      nir_foreach_instr(instr, block) {
         if (instr->type == nir_instr_type_alu && usel_picks_result(nir_instr_as_alu(instr), at)) {
            instr->pass_flags |= USEL_RESULT;
            util_dynarray_append(&s->inside, instr);
         }
      }
   }

   /* Only if no more values are live after than before */
   for (unsigned i = 0; i < s->num; ++i)
      results += usel_used_elsewhere(phi[i]);
   util_dynarray_foreach(&s->inside, nir_instr *, instr)
      results += usel_used_elsewhere(&nir_instr_as_alu(*instr)->def);

   util_dynarray_foreach(&s->inside, nir_instr *, instr) {
      if (results <= s->num) {
         nir_alu_instr *sel = nir_instr_as_alu(*instr);

         for (unsigned i = 0; i < 3; ++i)
            usel_hoist(sel->src[i].src.ssa, at, &cursor);
         (*instr)->pass_flags |= USEL_FIXED;
         nir_instr_move(cursor, *instr);
         cursor = nir_after_instr(*instr);
         (*instr)->index = 0;
      }
   }
   util_dynarray_foreach(&s->inside, nir_instr *, instr)
      (*instr)->pass_flags &= ~USEL_RESULT;
   for (unsigned i = 0; i < s->num; ++i)
      nir_def_instr(phi[i])->pass_flags &= ~USEL_RESULT;
}

static void
usel_branch(struct usel *s)
{
   nir_instr *before = &usel_last(&s->chain[0])->instr;
   const unsigned at = before->index, other = 3 - s->side;
   const bool word_test = usel_is_word_test(s);
   nir_builder b = nir_builder_at(nir_before_instr(before));
   nir_cursor cursor = b.cursor;
   nir_def *else_val[USEL_MAX], *then_val[USEL_MAX], *phi[USEL_MAX];

   for (unsigned i = 0; i < s->num; ++i) {
      for (unsigned j = 0; j < s->chain[i].depth; ++j)
         usel_hoist(s->chain[i].sel[j]->src[0].src.ssa, at, &cursor);
      usel_hoist(usel_last(&s->chain[i])->src[other].src.ssa, at, &cursor);
   }
   util_dynarray_foreach(&s->inside, nir_instr *, instr) {
      nir_alu_instr *alu = nir_instr_as_alu(*instr);

      for (unsigned i = 0; i < nir_op_infos[alu->op].num_inputs; ++i) {
         if (!(nir_def_instr(alu->src[i].src.ssa)->pass_flags & USEL_INSIDE))
            usel_hoist(alu->src[i].src.ssa, at, &cursor);
      }
   }

   b.cursor = nir_before_instr(before);

   nir_def *any = word_test ? usel_word_test(&b, s) : NULL;
   const bool same = usel_all_same(s);

   for (unsigned i = 0; i < s->num; ++i) {
      nir_alu_instr *sel = s->chain[i].sel[0];

      if (!word_test) {
         bool seen = false;
         for (unsigned k = 0; k < i && !seen; ++k)
            seen = nir_scalar_equal(usel_cond(sel), usel_cond(s->chain[k].sel[0]));
         if (!seen) {
            nir_def *cond = nir_ssa_for_alu_src(&b, sel, 0);
            if (s->side == 2)
               cond = nir_inot(&b, cond);
            any = any ? nir_ior(&b, any, cond) : cond;
         }
      }
      else_val[i] = nir_ssa_for_alu_src(&b, usel_last(&s->chain[i]), other);
   }

   /* In program order */
   qsort(util_dynarray_begin(&s->inside), util_dynarray_num_elements(&s->inside, nir_instr *),
         sizeof(nir_instr *), usel_cmp_index);

   nir_if *nif = nir_push_if(&b, any);
   nif->control = nir_selection_control_dont_flatten;

   util_dynarray_foreach(&s->inside, nir_instr *, instr) {
      (*instr)->pass_flags &= ~USEL_INSIDE;
      nir_instr_move(b.cursor, *instr);
      b.cursor = nir_after_instr(*instr);
   }

   for (unsigned i = 0; i < s->num; ++i) {
      const struct usel_chain *c = &s->chain[i];
      nir_def *val = else_val[i];

      for (unsigned j = c->depth; j-- > 0;) {
         nir_def *heavy = nir_ssa_for_alu_src(&b, c->sel[j], s->side), *cond;

         if (same) {
            val = heavy;
            continue;
         }
         if (word_test) {
            /* Its own copy of the field: nothing outside may need it any more. */
            nir_def *field = nir_ushr_imm(&b, nir_mov_scalar(&b, c->key[j].root),
                                          c->key[j].shift);
            field = nir_iand_imm(&b, field, BITFIELD_MASK(c->key[j].bits));
            cond = c->key[j].op == nir_op_ieq ? nir_ieq_imm(&b, field, c->key[j].value)
                                              : nir_ine_imm(&b, field, c->key[j].value);
            cond->divergent = false;
         } else {
            cond = nir_ssa_for_alu_src(&b, c->sel[j], 0);
         }
         b.fp_math_ctrl = c->sel[j]->fp_math_ctrl;
         val = s->side == 1 ? nir_bcsel(&b, cond, heavy, val) : nir_bcsel(&b, cond, val, heavy);
         /* The outermost select of a chain is the narrower test; it may get a branch of its own
          * in here. */
         nir_def_instr(val)->pass_flags = j == 0 && c->depth > 1 ? 0 : USEL_DONE;
      }
      then_val[i] = val;
   }
   nir_pop_if(&b, nif);

   for (unsigned i = 0; i < s->num; ++i)
      phi[i] = nir_if_phi(&b, then_val[i], else_val[i]);
   for (unsigned i = 0; i < s->num; ++i) {
      nir_def_replace(&s->chain[i].sel[0]->def, phi[i]);
      for (unsigned j = 1; j < s->chain[i].depth; ++j)
         nir_instr_remove(&s->chain[i].sel[j]->instr);
      nir_def_instr(phi[i])->pass_flags = 0;
   }
   usel_gather(s, phi);
}

/* Returns whether it has to be called again */
static bool
usel_once(nir_function_impl *impl, struct usel *s, unsigned min)
{
   bool again = false;

   nir_foreach_block(block, impl) {
      s->block = block;
      nir_foreach_instr(instr, block) {
         if (!usel_candidate(instr))
            continue;

         nir_alu_instr *sel = nir_instr_as_alu(instr);
         if (usel_is_inner(sel)) {
            again = true;
            continue;
         }
         for (unsigned side = 1; side <= 2; ++side) {
            if (usel_find_group(s, sel, side, min)) {
               usel_branch(s);
               s->progress = true;
               return true;
            }
         }
         instr->pass_flags |= USEL_DONE;
      }
   }
   return again;
}

bool
pan_nir_g2_uniform_select(nir_shader *nir)
{
   const unsigned min = pan_g2_uniform_select();
   bool any = false;

   if (!min)
      return false;

   nir_divergence_analysis(nir);

   nir_foreach_function_impl(impl, nir) {
      struct usel s = {0};
      bool again;

      util_dynarray_init(&s.inside, NULL);
      util_dynarray_init(&s.touched, NULL);
      nir_foreach_block(block, impl) {
         nir_foreach_instr(instr, block)
            instr->pass_flags = 0;
      }

      do {
         nir_index_instrs(impl);
         nir_index_ssa_defs(impl);
         s.inside_uses = calloc(impl->ssa_alloc, sizeof(*s.inside_uses));
         again = s.inside_uses && usel_once(impl, &s, min);
         free(s.inside_uses);
      } while (again);

      util_dynarray_fini(&s.inside);
      util_dynarray_fini(&s.touched);
      any |= nir_progress(s.progress, impl, nir_metadata_none);
   }
   return any;
}
