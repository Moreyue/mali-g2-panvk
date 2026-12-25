/* Random programs with just enough synchronization, checked against a model of the Vulkan rules.
 *
 * usage: vulkan_syncfuzz <driver.so> <first seed> <programs> [items per program]
 * A program is a list of dispatches, render passes with one to three draws, copies, barriers, events and command
 * buffer cuts that share a few buffer cells and images. Each write puts a new value somewhere and each read is
 * written down, so a read that comes too early or too late shows. Shaders take a random while first.
 * The model follows every access through the barriers behind it: which stages come after it (chains of barriers, and
 * the stages before and after the named ones, included), whether its data is available, and to what it is visible.
 * Before an op the program gets a random barrier, chain or event the model finds sufficient, and none if what is there
 * already does; other barriers are thrown in. So nothing tells the driver what a wait is for.
 * A program that reads or leaves something wrong is run again a few times and cut down to the fewest items that
 * still fail, then printed. SYNCFUZZ_SHRINK=<n>: only the first n (default 2). SYNCFUZZ_DUMP=1 prints every program.
 * SYNCFUZZ_SAVE=<directory> keeps what is left of a failing program there as <seed>.prog; with @<file> in place of the
 * first seed that program runs <programs> times (and is printed) instead.
 * SYNCFUZZ_INITWAIT=1: the commands that put the first values in place are done before the program starts.
 * SYNCFUZZ_PUSH=1: vkCmdPushDescriptorSetKHR in place of descriptor sets.
 * SYNCFUZZ_SMALLFILL=1: vkCmdFillBuffer writes only the cell itself, 32 bytes at a time.
 * SYNCFUZZ_FILL_CHAIN=1: repeated small fills interleaved with independent and conflicting dispatches.
 * SYNCFUZZ_SECONDARY=<bits>, 1: every other stretch between two command buffer cuts that are no submits goes into a
 * secondary command buffer; 2: so do the draws of every render pass a primary one begins.
 * SYNCFUZZ_RESET=1: events are reset by the GPU once they have been waited for, and used again after a barrier.
 * SYNCFUZZ_REPEAT=1: every other value is one of two, so that things often go back to what they were.
 * SYNCFUZZ_DEPTH=1: passes also have a depth image, a second target or no colour at all; draws write depth or are drawn
 * only where it is what it should be; shaders and copies read depth.
 * SYNCFUZZ_AREA=1: the render area of some passes is no larger than their draws need.
 * Prints SYNCFUZZ_RESULT programs=<n> bad=<n>.
 */
#define _POSIX_C_SOURCE 200809L
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <hardware/hwvulkan.h>
#include <dlfcn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct { uint8_t kind, src, dst, pos; const uint32_t *code; size_t size; } Spv;
#include "syncfuzz_spv.h"

#define CHECK(call) do { VkResult r_ = (call); if (r_ != VK_SUCCESS) { \
   fprintf(stderr, "%s failed: %d\n", #call, r_); exit(1); } } while (0)

#define CELLS 8                 /* buffer cells; the last two may be filled, and are never indices or arguments */
#define TARGETS 3               /* render targets */
#define IMAGES (TARGETS + 2)    /* the others are plain images; STORAGE_FROM and up take image stores */
#define STORAGE_FROM 2
#define DEPTHS 2                /* depth images: D24S8 and D32F */
#define DEPTH0 (CELLS + IMAGES)
#define RES (DEPTH0 + DEPTHS)
#define CELL (256 * 1024)       /* what a long copy moves; the cell itself is at the end */
#define PLACE 256
#define SPAN 256                /* images: SPAN x SPAN with a spot every SPAN / 16 */
#define SPOTS 256
#define SHARED 4                /* spots written again and again; every other one is written once */
#define MAX_ITEMS 160
#define MAX_DRAWS 3
#define SLOTS (MAX_ITEMS * (MAX_DRAWS + 1))
#define EVENTS 12
#define QUERIES 32
#define MAX_READS 40
#define MAGIC 0xdecade5u         /* what the slow loops never come to; no seed of theirs either */

#define FUNCS(F) \
   F(vkGetDeviceQueue) F(vkCreateBuffer) F(vkGetBufferMemoryRequirements) F(vkAllocateMemory) \
   F(vkBindBufferMemory) F(vkMapMemory) F(vkCreateImage) F(vkGetImageMemoryRequirements) \
   F(vkBindImageMemory) F(vkCreateImageView) F(vkCreateRenderPass) F(vkCreateFramebuffer) \
   F(vkCreateShaderModule) F(vkCreatePipelineLayout) F(vkCreateGraphicsPipelines) \
   F(vkCreateComputePipelines) F(vkCreateDescriptorSetLayout) F(vkCreateDescriptorPool) \
   F(vkAllocateDescriptorSets) F(vkUpdateDescriptorSets) F(vkCreateCommandPool) F(vkResetCommandPool) \
   F(vkAllocateCommandBuffers) F(vkBeginCommandBuffer) F(vkEndCommandBuffer) F(vkCmdUpdateBuffer) \
   F(vkCmdCopyBuffer) F(vkCmdFillBuffer) F(vkCmdPipelineBarrier) F(vkCmdBeginRenderPass) \
   F(vkCmdEndRenderPass) F(vkCmdBindPipeline) F(vkCmdPushConstants) F(vkCmdDraw) \
   F(vkCmdDrawIndexed) F(vkCmdDrawIndirect) F(vkCmdBindVertexBuffers) F(vkCmdBindIndexBuffer) \
   F(vkCmdSetScissor) F(vkCmdSetViewport) F(vkCmdCopyImageToBuffer) F(vkCmdBindDescriptorSets) \
   F(vkCmdDispatch) F(vkCmdDispatchIndirect) F(vkCreateQueryPool) F(vkCmdResetQueryPool) F(vkCmdCopyQueryPoolResults) \
   F(vkCmdBeginQuery) F(vkCmdEndQuery) F(vkCreateSampler) F(vkCmdCopyBufferToImage) F(vkCmdCopyImage) \
   F(vkCmdClearColorImage) F(vkCmdClearDepthStencilImage) F(vkCmdExecuteCommands) F(vkCreateFence) F(vkResetFences) F(vkWaitForFences) F(vkQueueSubmit) \
   F(vkGetBufferDeviceAddress) F(vkCreateEvent) F(vkCmdSetEvent) F(vkCmdWaitEvents) F(vkCmdResetEvent) F(vkResetEvent) \
   F(vkCmdPipelineBarrier2KHR) F(vkCmdSetEvent2KHR) F(vkCmdWaitEvents2KHR) F(vkCmdResetEvent2KHR)
#define F(n) static PFN_##n n;
FUNCS(F)
#undef F

/* ---- random numbers ---- */
static uint64_t rng;
static uint32_t
rnd(uint32_t n)
{
   uint64_t z = (rng += 0x9e3779b97f4a7c15ull);
   z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
   z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
   return (uint32_t)((z ^ (z >> 31)) >> 16) % n;
}
#define CHANCE(p) (rnd(100) < (p))

/* ---- programs ---- */
enum { ST_IND, ST_VIN, ST_VS, ST_EFT, ST_FS, ST_LFT, ST_COL, ST_CS, ST_XFER, ST_COUNT };
#define S(n) (1u << ST_##n)
#define S_GFX (S(IND) | S(VIN) | S(VS) | S(EFT) | S(FS) | S(LFT) | S(COL))
#define S_ALL ((1u << ST_COUNT) - 1)
static const char *stname[] = {"IND", "VIN", "VS", "EFT", "FS", "LFT", "COL", "CS", "XFER"};
static const VkPipelineStageFlags stbit[] = {
   VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
   VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
   VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT};
#define A_READS (VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_INDEX_READ_BIT | VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | \
   VK_ACCESS_UNIFORM_READ_BIT | VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT | \
   VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT)
#define A_WRITES (VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT | \
   VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT)
#define A_DEPTH (VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT)
#define A_MR VK_ACCESS_MEMORY_READ_BIT
#define A_MW VK_ACCESS_MEMORY_WRITE_BIT
#define A_SH (VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_UNIFORM_READ_BIT)
static uint32_t stacc[] = { /* the tests get A_DEPTH with SYNCFUZZ_DEPTH */
   VK_ACCESS_INDIRECT_COMMAND_READ_BIT, VK_ACCESS_INDEX_READ_BIT | VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT, A_SH, 0, A_SH, 0,
   VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, A_SH,
   VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT};

enum { I_CS, I_PASS, I_COPY, I_BAR, I_SET, I_WAIT, I_CUT, I_RESET };
enum { C_CELL, C_CELL_LONG, C_LOG, C_TO_IMG, C_IMG_LOG, C_IMG, C_FILL, C_UPDATE, C_QUERY, C_CLEAR, C_COUNT, C_DEPTH_LOG = C_COUNT, C_DEPTH_CLEAR };
static const char *cname[] = {"cell", "cell-long", "log", "to-image", "image-log", "image", "fill", "update", "query", "clear", "depth-log", "depth-clear"};
#define FROM_VALUE(k) ((k) == C_FILL || (k) == C_UPDATE || (k) == C_CLEAR || (k) == C_DEPTH_CLEAR)
#define TO_LOG(k) ((k) == C_LOG || (k) == C_IMG_LOG || (k) == C_QUERY || (k) == C_DEPTH_LOG)
/* What a depth image holds of a value; divided by 65535. */
#define DV(v) ((v) % 60000)
/* where a shader reads: see common.glsl */
enum { K_NONE, K_SSBO, K_SSBO0, K_UBO, K_UBO0, K_BDA, K_TEX, K_ATTR, K_INDEX, K_VARYING, K_IND, K_DEPTH };
/* A dispatch with K_IND takes its size from the cell; the shader writes down how large it is, GROUPS(value). */
#define GROUPS(v) (1 + (v) % 5)
static const char *kname[] = {"-", "ssbo", "ssbo0", "ubo", "ubo0", "bda", "tex", "attr", "index", "varying", "indirect", "depth"};

typedef struct {
   uint8_t vsrc, fsrc;      /* at most one of them reads a resource */
   uint8_t vst, fst, pos;   /* which half stores to dst; whether the position depends on what was read */
   uint8_t res, spot, dst;  /* resource read (and texel); cell written */
   uint8_t out;             /* spot the colour goes to */
   int8_t query;
   uint8_t z;               /* 1 writes DV(value) as depth, 2 is only drawn where the depth is what the model has */
   uint32_t vs_iters, fs_iters, value;
} Draw;
typedef struct {
   uint32_t src, dst, sa, da; /* stages (our bits) and accesses (Vulkan's) */
   uint32_t res;              /* 0: memory barrier; else one barrier per resource in it */
   uint8_t legacy, ends;      /* not vkCmdPipelineBarrier2; TOP/BOTTOM_OF_PIPE where they mean everything */
} Bar;
typedef struct {
   uint8_t type, target, ndraws, kind, src, spot, dstk, dst, dspot, ev, submit; /* kind of a pass: 1 clears the target to value */
   /* Also of a pass: src, one more than a second target; spot, 1 for no colour; dstk, 1 for depth image dst, 2 clears it to DV(value);
    * ev, 1 for a render area just around the spots drawn to. */
   int8_t query;
   uint16_t slot;
   uint32_t iters, value;
   Draw d[MAX_DRAWS];
   Bar b;
} Item;

/* ---- the model ---- */
typedef struct {
   uint8_t stage, write;
   uint32_t access;
   uint32_t after, avail;     /* stages of later ops that come after it; and after its data was made available */
   uint32_t vis[ST_COUNT];
   uint32_t ev_x, ev_a;       /* events set since that cover it */
} Acc;
typedef struct { bool has_w; int nr; Acc w, r[MAX_READS]; uint32_t value[SPOTS]; } Res;
typedef struct {
   Res r[RES];
   uint32_t set, waited, reset, ended; /* events, queries */
   uint32_t log[SLOTS]; uint8_t has_log[SLOTS]; /* 2 and up: as depth image has_log - 2 holds it */
} Model;
typedef struct { uint8_t res, stage, write; uint32_t access; } Use;
#define MAX_USES (4 * MAX_DRAWS + 3)
/* Depth is loaded by the early tests and stored by the late ones. */
#define USE_STAGES(u) ((u)->stage == ST_LFT ? S(EFT) | S(LFT) : 1u << (u)->stage)

static uint32_t
earlier(uint32_t s)
{
   for (int i = ST_COL; i >= 0; i--)
      if (s & (1u << i)) { s |= (2u << i) - 1; break; }
   /* DRAW_INDIRECT comes before COMPUTE_SHADER for a dispatch; that this goes for the arguments of draws as well is
    * reading a lot into it, so do not count on it. */
   return s;
}
static uint32_t
later(uint32_t s)
{
   if (s & S(IND)) s |= S(CS);
   for (int i = 0; i <= ST_COL; i++)
      if (s & (1u << i)) { s |= S_GFX & ~((1u << i) - 1); break; }
   return s;
}
static bool
covers(uint32_t mask, uint32_t a)
{
   if (mask & A_MR) mask |= A_READS;
   if (mask & A_MW) mask |= A_WRITES;
   return (mask & a) == a;
}

static void
acc_barrier(Acc *a, const Bar *b, bool in_res, bool x, bool av)
{
   if (x) a->after |= later(b->dst);
   if (av) {
      a->avail |= later(b->dst);
      for (int s = 0; in_res && s < ST_COUNT; s++)
         if (b->dst & (1u << s)) a->vis[s] |= b->da;
   }
}
static void
acc_covered(const Acc *a, const Bar *b, bool in_res, bool *x, bool *av)
{
   const uint32_t src = earlier(b->src);
   *x = ((1u << a->stage) & src) || (a->after & src);
   *av = a->write && ((in_res && (b->src & (1u << a->stage)) && covers(b->sa, a->access & A_WRITES)) || (a->avail & src));
}
/* ev < 0: a barrier; else the event is set (wait 0) or waited for. */
static void
model_barrier(Model *m, const Bar *b, int ev, bool wait)
{
   for (int i = 0; i < RES; i++) {
      const bool in_res = !b->res || (b->res >> i & 1);
      for (int k = m->r[i].has_w ? -1 : 0; k < m->r[i].nr; k++) {
         Acc *a = k < 0 ? &m->r[i].w : &m->r[i].r[k];
         bool x, av;
         if (ev >= 0 && wait) {
            x = a->ev_x >> ev & 1; av = a->ev_a >> ev & 1;
         } else {
            acc_covered(a, b, in_res, &x, &av);
         }
         if (ev >= 0 && !wait) {
            a->ev_x |= (uint32_t)x << ev; a->ev_a |= (uint32_t)av << ev;
         } else {
            acc_barrier(a, b, in_res, x, av);
         }
      }
   }
}
static bool
use_ok(const Model *m, const Use *u)
{
   const Res *r = &m->r[u->res];
   const uint32_t st = USE_STAGES(u);
   for (int s = 0; r->has_w && s < ST_COUNT; s++)
      if ((st >> s & 1) && (!(r->w.after >> s & 1) || !covers(r->w.vis[s], u->access))) return false;
   for (int k = 0; u->write && k < r->nr; k++)
      if (~r->r[k].after & st) return false;
   return u->write || r->nr < MAX_READS;
}
static void
use_add(Model *m, const Use *u)
{
   Res *r = &m->r[u->res];
   Acc a = {.stage = u->stage, .write = u->write, .access = u->access};
   if (u->write) { r->w = a; r->has_w = true; r->nr = 0; }
   else r->r[r->nr++] = a;
}

static int
read_use(Use *u, int kind, int stage, int res)
{
   if (kind == K_NONE || kind == K_VARYING) return 0;
   *u = (Use){res, stage, 0, VK_ACCESS_SHADER_READ_BIT};
   if (kind == K_UBO || kind == K_UBO0) u->access = VK_ACCESS_UNIFORM_READ_BIT;
   if (kind == K_ATTR) { u->stage = ST_VIN; u->access = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT; }
   if (kind == K_INDEX) { u->stage = ST_VIN; u->access = VK_ACCESS_INDEX_READ_BIT; }
   if (kind == K_IND) { u->stage = ST_IND; u->access = VK_ACCESS_INDIRECT_COMMAND_READ_BIT; }
   return 1;
}
/* What an item touches; -1 if it steps on its own toes. */
static int
uses(const Item *it, Use *u)
{
   int n = 0;
   if (it->type == I_CS) {
      n += read_use(u + n, it->kind, ST_CS, it->src);
      if (it->dstk) u[n++] = (Use){it->dst, ST_CS, 1, VK_ACCESS_SHADER_WRITE_BIT};
   } else if (it->type == I_COPY) {
      if (!FROM_VALUE(it->kind) && it->kind != C_QUERY)
         u[n++] = (Use){it->src, ST_XFER, 0, VK_ACCESS_TRANSFER_READ_BIT};
      if (!TO_LOG(it->kind))
         u[n++] = (Use){it->dst, ST_XFER, 1, VK_ACCESS_TRANSFER_WRITE_BIT};
   } else if (it->type == I_PASS) {
      for (int i = 0; i < it->ndraws; i++) {
         const Draw *d = &it->d[i];
         n += read_use(u + n, d->vsrc, ST_VS, d->res);
         n += read_use(u + n, d->fsrc, ST_FS, d->res);
         if (d->vst) u[n++] = (Use){d->dst, ST_VS, 1, VK_ACCESS_SHADER_WRITE_BIT};
         if (d->fst) u[n++] = (Use){d->dst, ST_FS, 1, VK_ACCESS_SHADER_WRITE_BIT};
      }
      const uint32_t color = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
      if (!it->spot) u[n++] = (Use){CELLS + it->target, ST_COL, 1, color};
      if (it->src) u[n++] = (Use){CELLS + it->src - 1, ST_COL, 1, color};
      if (it->dstk) u[n++] = (Use){it->dst, ST_LFT, 1, A_DEPTH};
   }
   for (int i = 0; i < n; i++)
      for (int j = 0; j < i; j++)
         if (u[i].res == u[j].res && (u[i].write || u[j].write)) return -1;
   return n;
}

/* The render area of a pass, in steps of the grid the spots are on: x, y and how many. */
static void
area(const Item *it, int *a)
{
   int x0 = 0, y0 = 0, x1 = 15, y1 = 15;
   for (int i = 0; it->ev && i < it->ndraws; i++) {
      const int x = it->d[i].out % 16, y = it->d[i].out / 16;
      x0 = i && x0 < x ? x0 : x; x1 = i && x1 > x ? x1 : x;
      y0 = i && y0 < y ? y0 : y; y1 = i && y1 > y ? y1 : y;
   }
   a[0] = x0; a[1] = y0; a[2] = x1 - x0 + 1; a[3] = y1 - y0 + 1;
}

/* Runs one item through the model; false if it is not allowed there. */
static bool
model_item(Model *m, const Item *it)
{
   Use u[MAX_USES];
   if (it->type == I_BAR) {
      if (it->b.src == S_ALL && it->b.dst == S_ALL) m->reset = 0;
      model_barrier(m, &it->b, -1, false);
      return true;
   }
   if (it->type == I_RESET) {
      /* The stages are those that have waited for it. */
      if (!(m->waited >> it->ev & 1)) return false;
      m->set &= ~(1u << it->ev); m->waited &= ~(1u << it->ev); m->reset |= 1u << it->ev;
      for (int i = 0; i < RES; i++) {
         Res *r = &m->r[i];
         r->w.ev_x &= ~(1u << it->ev); r->w.ev_a &= ~(1u << it->ev);
         for (int k = 0; k < r->nr; k++) { r->r[k].ev_x &= ~(1u << it->ev); r->r[k].ev_a &= ~(1u << it->ev); }
      }
      return true;
   }
   if (it->type == I_SET) {
      if ((m->set | m->reset) >> it->ev & 1) return false;
      m->set |= 1u << it->ev;
      model_barrier(m, &it->b, it->ev, false);
      return true;
   }
   if (it->type == I_WAIT) {
      if (!(m->set >> it->ev & 1) || (m->waited >> it->ev & 1)) return false;
      m->waited |= 1u << it->ev;
      model_barrier(m, &it->b, it->ev, true);
      return true;
   }
   if (it->type == I_CUT) return true;
   if (it->type == I_COPY && it->kind == C_QUERY && !(m->ended >> it->query & 1)) return false;
   const int n = uses(it, u);
   if (n < 0) return false;
   for (int i = 0; i < n; i++)
      if (!use_ok(m, &u[i])) return false;
   for (int i = 0; i < n; i++)
      if (u[i].write || m->r[u[i].res].nr < MAX_READS) use_add(m, &u[i]);
      else return false;

   if (it->type == I_CS) {
      if (it->kind) { m->log[it->slot] = m->r[it->src].value[it->src < CELLS ? 0 : it->spot]; m->has_log[it->slot] = 1; }
      if (it->kind == K_IND) m->log[it->slot] = GROUPS(m->log[it->slot]);
      if (it->dstk) m->r[it->dst].value[it->dstk == 1 ? 0 : it->dspot] = it->value;
   } else if (it->type == I_COPY) {
      uint32_t v = FROM_VALUE(it->kind) ? it->value : it->kind == C_QUERY ? 1 :
                   m->r[it->src].value[it->src < CELLS ? 0 : it->spot];
      if (TO_LOG(it->kind)) { m->log[it->slot] = v; m->has_log[it->slot] = it->kind == C_DEPTH_LOG ? 2 + it->src - DEPTH0 : 1; }
      else if (it->kind == C_DEPTH_CLEAR) for (int s = 0; s < SPOTS; s++) m->r[it->dst].value[s] = DV(v);
      else if (it->kind == C_CLEAR) for (int s = 0; s < SPOTS; s++) m->r[it->dst].value[s] = v;
      else m->r[it->dst].value[it->dst < CELLS ? 0 : it->dspot] = v;
   } else {
      uint32_t *to[2] = {it->spot ? NULL : m->r[CELLS + it->target].value, it->src ? m->r[CELLS + it->src - 1].value : NULL};
      uint32_t *depth = it->dstk ? m->r[it->dst].value : NULL;
      int a[4];
      area(it, a);
      for (int s = 0; s < SPOTS; s++) {
         if ((unsigned)(s % 16 - a[0]) >= (unsigned)a[2] || (unsigned)(s / 16 - a[1]) >= (unsigned)a[3]) continue;
         for (int c = 0; it->kind && c < 2; c++) if (to[c]) to[c][s] = it->value;
         if (it->dstk == 2) depth[s] = DV(it->value);
      }
      for (int i = 0; i < it->ndraws; i++) {
         const Draw *d = &it->d[i];
         uint32_t v = d->value;
         if (d->vsrc || (d->fsrc && d->fsrc != K_VARYING)) v = m->r[d->res].value[d->res < CELLS ? 0 : d->spot];
         for (int c = 0; c < 2; c++) if (to[c]) to[c][d->out] = v;
         if (d->z == 1) depth[d->out] = DV(d->value);
         if (d->vst || d->fst) m->r[d->dst].value[0] = d->value;
         if (d->query >= 0) m->ended |= 1u << d->query;
      }
   }
   return true;
}

/* ---- making programs ---- */
static uint32_t serial = 1000;
static bool reset, repeat, depths, areas, fill_chain;
static struct { Item it[MAX_ITEMS]; int n, max; Model m; int events, queries; uint32_t next_spot[IMAGES + DEPTHS], last_spot[IMAGES + DEPTHS], last_target, last_depth; } g;
static Model scratch;
static bool no_vst; /* the driver has no stores in vertex shaders */

static void
emit(const Item *it)
{
   Item *to = &g.it[g.n];
   if (g.n >= MAX_ITEMS) return;
   *to = *it;
   if (!model_item(&g.m, to)) { fprintf(stderr, "generator made something invalid\n"); exit(1); }
   g.n++;
}
static uint32_t
rnd_stages(uint32_t some)
{
   uint32_t s = some;
   if (!s || CHANCE(30)) s |= 1u << rnd(ST_COUNT);
   if (CHANCE(15)) s |= 1u << rnd(ST_COUNT);
   if (CHANCE(5)) s |= S_GFX;
   return s;
}
static uint32_t
legal(uint32_t stages, uint32_t acc)
{
   uint32_t ok = A_MR | A_MW;
   for (int s = 0; s < ST_COUNT; s++)
      if (stages & (1u << s)) ok |= stacc[s];
   return acc & ok;
}
static uint32_t
rnd_access(uint32_t stages, uint32_t need)
{
   switch (rnd(4)) {
   case 0: return legal(stages, need);
   case 1: return A_MR | A_MW;
   case 2: return legal(stages, A_READS | A_WRITES);
   default: return need & A_WRITES && !(need & A_READS) && CHANCE(50) ? A_MW : legal(stages, need) | (CHANCE(30) ? A_MR : 0);
   }
}
static void
bar_form(Bar *b, bool event)
{
   b->legacy = CHANCE(60);
   b->ends = CHANCE(50);
   if (event || CHANCE(75)) return;
   const uint32_t n = depths ? RES : DEPTH0;
   b->res = rnd(1u << n) | rnd(1u << n);
}
static bool
satisfied(const Model *m, const Use *u, int n)
{
   for (int i = 0; i < n; i++)
      if (!use_ok(m, &u[i])) return false;
   return true;
}
/* Puts what item it still needs in front of it. */
static void
synchronize(const Item *it)
{
   Use u[MAX_USES];
   const int n = uses(it, u);

   if (satisfied(&g.m, u, n)) return;
   /* Events that have been set and are enough? */
   const uint32_t open = g.m.set & ~g.m.waited;
   for (int e = 0; e < EVENTS; e++) {
      if (!(open >> e & 1)) continue;
      Item w = {.type = I_WAIT, .ev = e};
      for (int k = 0; k < g.n; k++)
         if (g.it[k].type == I_SET && g.it[k].ev == e) w.b = g.it[k].b;
      scratch = g.m;
      model_item(&scratch, &w);
      if (satisfied(&scratch, u, n)) { emit(&w); return; }
   }
   for (int t = 0; t < 30; t++) {
      Bar b[2] = {0};
      int nb = 1;
      uint32_t dst = 0, da = 0, src = 0, sa = 0;
      for (int i = 0; i < n; i++) {
         const Res *r = &g.m.r[u[i].res];
         if (use_ok(&g.m, &u[i])) continue;
         dst |= USE_STAGES(&u[i]); da |= u[i].access;
         for (int k = r->has_w ? -1 : 0; k < (u[i].write ? r->nr : 0); k++) {
            const Acc *a = k < 0 ? &r->w : &r->r[k];
            if (k >= 0 && !(~a->after & USE_STAGES(&u[i]))) continue;
            /* Through what already comes after it, or straight from it. */
            uint32_t via = a->after;
            if (via && CHANCE(60)) {
               int s = rnd(ST_COUNT);
               while (!(via >> s & 1)) s = (s + 1) % ST_COUNT;
               src |= 1u << s;
               if (k < 0 && !a->avail) sa |= a->access & A_WRITES;
            } else {
               src |= 1u << a->stage;
               if (k < 0) sa |= a->access & A_WRITES;
            }
         }
      }
      if (CHANCE(20)) { b[0].src = S_ALL; b[0].sa = A_MR | A_MW; }
      else { b[0].src = CHANCE(25) ? rnd_stages(src) : src; b[0].sa = rnd_access(b[0].src, sa); if (CHANCE(20)) b[0].sa = legal(b[0].src, sa); }
      if (CHANCE(20)) { b[0].dst = S_ALL; b[0].da = A_MR | A_MW; }
      else { b[0].dst = CHANCE(25) ? rnd_stages(dst) : dst; b[0].da = rnd_access(b[0].dst, da); }
      if (CHANCE(30)) { /* two of them through a third stage */
         const uint32_t mid = CHANCE(10) ? S_ALL : 1u << rnd(ST_COUNT);
         b[1] = b[0];
         b[0].dst = mid; b[0].da = CHANCE(50) ? 0 : rnd_access(mid, A_READS);
         b[1].src = mid; b[1].sa = CHANCE(50) ? 0 : rnd_access(mid, A_WRITES);
         nb = 2;
      }
      scratch = g.m;
      for (int i = 0; i < nb; i++) { bar_form(&b[i], false); model_barrier(&scratch, &b[i], -1, false); }
      if (!satisfied(&scratch, u, n)) continue;
      for (int i = 0; i < nb; i++) emit(&(Item){.type = I_BAR, .b = b[i]});
      return;
   }
   Item all = {.type = I_BAR, .b = {S_ALL, S_ALL, A_MR | A_MW, A_MR | A_MW, 0, 1, 0}};
   emit(&all);
}

static uint32_t
rnd_iters(void)
{
   const uint32_t p = rnd(100);
   return p < 50 ? 0 : p < 65 ? 2000 : p < 90 ? 20000 : 100000;
}
static uint8_t
new_spot(int img)
{
   if (g.next_spot[img] >= SPOTS) return rnd(SHARED);
   return g.last_spot[img] = g.next_spot[img]++;
}
static uint8_t
read_spot(int img)
{
   return CHANCE(50) ? rnd(SHARED) : g.last_spot[img];
}
/* A resource for a read of this kind. */
static uint8_t
read_res(int kind, uint8_t *spot, int not_img)
{
   if (kind == K_TEX) {
      int i;
      do i = rnd(IMAGES); while (i == not_img);
      *spot = read_spot(i);
      return CELLS + i;
   }
   if (kind == K_DEPTH) {
      const int i = CHANCE(60) ? (int)g.last_depth : (int)rnd(DEPTHS);
      *spot = read_spot(IMAGES + i);
      return DEPTH0 + i;
   }
   return rnd(kind == K_INDEX || kind == K_IND ? CELLS - 2 : CELLS);
}

static uint32_t
new_value(void)
{
   serial++;
   return repeat && CHANCE(50) ? 11 + rnd(2) : serial - 1;
}
static bool
make_op(Item *it, int slot)
{
   const uint32_t p = rnd(100);
   memset(it, 0, sizeof(*it));
   it->slot = slot * (MAX_DRAWS + 1);
   it->value = new_value();
   it->iters = rnd_iters();
   if (p < 22) {
      it->type = I_CS;
      it->dstk = rnd(3);
      it->kind = it->dstk && CHANCE(50) ? K_NONE : K_SSBO + rnd(K_TEX);
      if (it->kind && CHANCE(15)) it->kind = K_IND;
      if (depths && it->kind && CHANCE(20)) it->kind = K_DEPTH;
      if (it->kind) it->src = read_res(it->kind, &it->spot, -1);
      if (it->dstk == 1) it->dst = rnd(CELLS);
      if (it->dstk == 2) { const int i = STORAGE_FROM + rnd(IMAGES - STORAGE_FROM); it->dst = CELLS + i; it->dspot = rnd(SHARED); }
   } else if (p < 48) {
      it->type = I_COPY;
      it->kind = rnd(C_COUNT);
      if (CHANCE(30)) it->kind = rnd(2);
      if (depths && CHANCE(15)) it->kind = CHANCE(60) ? C_DEPTH_LOG : C_DEPTH_CLEAR;
      const int si = rnd(IMAGES), di = rnd(IMAGES);
      switch (it->kind) {
      case C_CELL: case C_CELL_LONG: it->src = rnd(CELLS - 2); it->dst = rnd(CELLS); break;
      case C_LOG: it->src = rnd(CELLS); break;
      case C_TO_IMG: it->src = rnd(CELLS); it->dst = CELLS + di; it->dspot = rnd(SHARED); break;
      case C_IMG_LOG: it->src = CELLS + si; it->spot = read_spot(si); break;
      case C_IMG: it->src = CELLS + si; it->spot = read_spot(si); it->dst = CELLS + di; it->dspot = rnd(SHARED); break;
      case C_FILL: it->dst = CELLS - 2 + rnd(2); break;
      case C_UPDATE: it->dst = rnd(CELLS); break;
      case C_CLEAR: it->dst = CELLS + (CHANCE(60) ? g.last_target : (uint32_t)di); break;
      case C_DEPTH_LOG: it->src = read_res(K_DEPTH, &it->spot, -1); break;
      case C_DEPTH_CLEAR: it->dst = DEPTH0 + rnd(DEPTHS); break;
      case C_QUERY: if (!g.queries) return false; it->query = rnd(g.queries); if (CHANCE(60)) it->query = g.queries - 1; break;
      }
   } else {
      it->type = I_PASS;
      it->target = CHANCE(65) ? g.last_target : rnd(TARGETS);
      it->ndraws = CHANCE(60) ? 1 : 2 + rnd(MAX_DRAWS - 1);
      it->kind = CHANCE(12);
      if (depths && CHANCE(65)) {
         it->dst = DEPTH0 + (CHANCE(70) ? g.last_depth : rnd(DEPTHS));
         it->dstk = CHANCE(25) ? 2 : 1;
         it->spot = CHANCE(25);
         if (it->spot) it->kind = 0;
      }
      if (depths && !it->spot && CHANCE(25)) it->src = 1 + (it->target + 1 + rnd(TARGETS - 1)) % TARGETS;
      for (int i = 0; i < it->ndraws; i++) {
         Draw *d = &it->d[i];
         d->query = -1;
         d->value = new_value();
         d->vs_iters = rnd_iters(); d->fs_iters = rnd_iters();
         const uint32_t q = rnd(100);
         if (q < 45) {
            d->vsrc = K_SSBO + rnd(K_IND - 1);
            if (d->vsrc == K_VARYING) d->vsrc = K_IND;
            d->fsrc = K_VARYING;
            d->pos = CHANCE(40);
            if (depths && CHANCE(15)) d->vsrc = K_DEPTH;
            d->res = read_res(d->vsrc, &d->spot, it->target);
         } else if (q < 75) {
            d->fsrc = K_SSBO + rnd(K_TEX);
            if (depths && CHANCE(30)) d->fsrc = K_DEPTH;
            d->res = read_res(d->fsrc, &d->spot, it->target);
         }
         if (CHANCE(q < 75 ? 15 : 60)) {
            d->dst = rnd(CELLS);
            if (CHANCE(50) && !no_vst) d->vst = 1; else d->fst = 1;
         }
         d->out = d->vsrc || d->fsrc || CHANCE(30) ? 255 : rnd(SHARED);
         if (it->dstk) { const uint32_t z = rnd(100); d->z = it->spot || z < 45 ? 1 : z < 80 ? 2 : 0; }
      }
      Use u[MAX_USES];
      if (uses(it, u) < 0) return false;
      for (int i = 0; i < it->ndraws; i++) {
         if (it->d[i].out == 255) it->d[i].out = new_spot(it->spot ? IMAGES + it->dst - DEPTH0 : it->target);
         if (it->dstk) g.last_spot[IMAGES + it->dst - DEPTH0] = it->d[i].out;
         if (it->src) g.last_spot[it->src - 1] = it->d[i].out;
         if (g.queries < QUERIES && CHANCE(12)) it->d[i].query = g.queries++;
      }
      if (areas) it->ev = CHANCE(45);
      if (!it->spot) g.last_target = it->target;
      if (it->dstk) g.last_depth = it->dst - DEPTH0;
   }
   Use u[MAX_USES];
   return uses(it, u) >= 0;
}

static void
model_init(Model *m, uint32_t init)
{
   memset(m, 0, sizeof(*m));
   for (int i = 0; i < RES; i++)
      for (int s = 0; s < SPOTS; s++) m->r[i].value[s] = init + (i < CELLS ? i : CELLS);
}

static void
generate(uint32_t seed, int items)
{
   rng = (uint64_t)seed * 0x2545f4914f6cdd1dull + 12345;
   memset(&g, 0, sizeof(g));
   for (int i = 0; i < IMAGES + DEPTHS; i++) { g.next_spot[i] = SHARED; }
   model_init(&g.m, 1);
   if (fill_chain) {
      const uint32_t marker = CELLS - 1 - rnd(2);
      const uint32_t stages = S(CS) | S(XFER);
      const uint32_t base = rnd(CELLS - 2);
      for (int i = 0; g.n < items; i++) {
         const uint32_t cell = (base + i / 2) % (CELLS - 2);
         const uint32_t phase = i % 8;
         Item it = {.slot = g.n * (MAX_DRAWS + 1), .value = new_value()};
         if (phase == 0 || phase == 2 || phase == 5 || phase == 7) {
            it.type = I_COPY;
            it.kind = C_FILL;
            it.dst = marker;
         } else {
            it.type = I_CS;
            it.iters = CHANCE(50) ? 20000 : rnd_iters();
            if (phase == 4 || phase == 6) {
               it.kind = CHANCE(50) ? K_SSBO : K_UBO;
               it.src = marker;
            } else {
               it.kind = K_NONE;
               it.dstk = 1;
               it.dst = phase == 3 && CHANCE(50) ? marker : cell;
            }
         }
         emit(&it);
         if (g.n < items)
            emit(&(Item){.type = I_BAR, .b = {stages, stages, A_MW, A_MR | A_MW, 0, CHANCE(50), 0}});
      }
      return;
   }
   while (g.n < items) {
      Item it;
      if (!make_op(&it, g.n)) continue;
      synchronize(&it);
      it.slot = g.n * (MAX_DRAWS + 1);
      emit(&it);
      Use u[MAX_USES];
      const int n = uses(&it, u);
      uint32_t st = 0, ac = 0;
      for (int i = 0; i < n; i++) { st |= USE_STAGES(&u[i]); ac |= u[i].access & A_WRITES; }
      const uint32_t p = rnd(100);
      if (p < 45) {
         Item b = {.type = p < 30 ? I_BAR : I_SET};
         int again = -1;
         for (int e = 0; reset && b.type == I_SET && e < g.events; e++)
            if (!(g.m.set >> e & 1)) again = e;
         if (b.type == I_SET && g.events >= EVENTS && again < 0) continue;
         b.b.src = CHANCE(25) ? S_ALL : st ? CHANCE(70) ? st : 1u << rnd(ST_COUNT) : S(XFER);
         b.b.sa = CHANCE(20) ? 0 : rnd_access(b.b.src, ac);
         b.b.dst = CHANCE(35) ? S_ALL : rnd_stages(0);
         b.b.da = CHANCE(15) ? 0 : rnd_access(b.b.dst, A_READS | (CHANCE(50) ? A_WRITES : 0));
         bar_form(&b.b, b.type == I_SET);
         if (b.type == I_SET && again >= 0) {
            Item all = {.type = I_BAR, .b = {.src = S_ALL, .dst = S_ALL, .legacy = CHANCE(50)}};
            if (g.m.reset >> again & 1) emit(&all);
            b.ev = again;
         } else if (b.type == I_SET) {
            b.ev = g.events++;
         }
         emit(&b);
      } else if (p < 53) {
         const uint32_t open = g.m.set & ~g.m.waited;
         for (int k = 0; open && k < g.n; k++) {
            if (g.it[k].type != I_SET || !(open >> g.it[k].ev & 1)) continue;
            bool later_one = false;
            for (int j = k + 1; j < g.n; j++) later_one |= g.it[j].type == I_SET && g.it[j].ev == g.it[k].ev;
            if (later_one) continue;
            Item w = {.type = I_WAIT, .ev = g.it[k].ev, .b = g.it[k].b};
            emit(&w);
            break;
         }
      } else if (p < 63) {
         emit(&(Item){.type = I_CUT, .submit = CHANCE(40)});
      }
      for (int e = 0; reset && e < EVENTS; e++) {
         if (!(g.m.waited >> e & 1) || !CHANCE(30)) continue;
         Item r = {.type = I_RESET, .ev = e};
         for (int k = 0; k < g.n; k++)
            if (g.it[k].type == I_WAIT && g.it[k].ev == e) r.b = g.it[k].b;
         emit(&r);
      }
   }
}

/* ---- printing ---- */
static void
print_mask(uint32_t s)
{
   if (s == S_ALL) { printf("ALL"); return; }
   if ((s & S_GFX) == S_GFX) { printf("GFX"); s &= ~S_GFX; if (s) printf("|"); }
   for (int i = 0; i < ST_COUNT; i++)
      if (s & (1u << i)) { s &= ~(1u << i); printf("%s%s", stname[i], s ? "|" : ""); }
}
static void
print_res(int r, int spot)
{
   if (r < CELLS) printf("cell%d", r);
   else if (r >= DEPTH0) printf("depth%d[%d]", r - DEPTH0, spot);
   else printf("%s%d[%d]", r - CELLS < TARGETS ? "target" : "image", r - CELLS, spot);
}
static void
print_program(const Item *its, int n)
{
   for (int i = 0; i < n; i++) {
      const Item *it = &its[i];
      printf("  %3d ", i);
      switch (it->type) {
      case I_CS:
         printf("dispatch slow=%u", it->iters);
         if (it->kind) { printf(" reads "); print_res(it->src, it->spot); printf(" (%s) to log %u", kname[it->kind], it->slot); }
         if (it->dstk) { printf(" writes "); print_res(it->dst, it->dspot); printf(" = %u", it->value); }
         break;
      case I_COPY:
         printf("copy %s", cname[it->kind]);
         if (it->kind == C_QUERY) printf(" %d", it->query);
         else if (!FROM_VALUE(it->kind)) { printf(" "); print_res(it->src, it->spot); }
         if (TO_LOG(it->kind)) printf(" to log %u", it->slot);
         else { printf(" to "); print_res(it->dst, it->dspot); if (FROM_VALUE(it->kind)) printf(" = %u", it->value); }
         break;
      case I_PASS:
         printf("pass");
         if (!it->spot) printf(" target%d", it->target);
         if (it->src) printf(" target%d", it->src - 1);
         if (it->kind) printf(" cleared to %u", it->value);
         if (it->dstk) printf(" depth%d", it->dst - DEPTH0);
         if (it->dstk == 2) printf(" cleared to %u", DV(it->value));
         if (it->ev) printf(" (small area)");
         for (int k = 0; k < it->ndraws; k++) {
            const Draw *d = &it->d[k];
            printf("%s draw", k ? ";" : ":");
            if (d->vsrc) { printf(" VS(slow=%u%s) reads ", d->vs_iters, d->pos ? ",pos" : ""); print_res(d->res, d->spot); printf(" (%s)", kname[d->vsrc]); }
            if (d->fsrc && d->fsrc != K_VARYING) { printf(" FS(slow=%u) reads ", d->fs_iters); print_res(d->res, d->spot); printf(" (%s)", kname[d->fsrc]); }
            if (d->vst || d->fst) printf(" %s(slow=%u) writes cell%d = %u", d->vst ? "VS" : "FS", d->vst ? d->vs_iters : d->fs_iters, d->dst, d->value);
            printf(" out[%d]", d->out);
            if (!d->vsrc && !d->fsrc) printf(" = %u (slow=%u)", d->value, d->fs_iters);
            if (d->z) printf(d->z == 1 ? " depth = %u" : " where the depth is right", DV(d->value));
            if (d->query >= 0) printf(" query %d", d->query);
         }
         break;
      case I_CUT: printf("%s", it->submit ? "submit" : "next command buffer"); break;
      case I_RESET: printf("reset event %d%s ", it->ev, it->b.legacy ? "" : "2"); print_mask(it->b.dst); break;
      default:
         printf("%s", it->type == I_BAR ? "barrier" : it->type == I_SET ? "set event" : "wait event");
         if (it->type != I_BAR) printf(" %d", it->ev);
         if (it->type == I_WAIT) break;
         printf("%s ", it->b.legacy ? "" : "2"); print_mask(it->b.src); printf(" -> "); print_mask(it->b.dst);
         printf(" access %x -> %x", it->b.sa, it->b.da);
         if (it->b.res) { printf(" only"); for (int r = 0; r < RES; r++) if (it->b.res >> r & 1) { printf(" "); print_res(r, 0); } }
         if (it->b.ends) printf(" ends");
      }
      printf("\n");
   }
}

/* ---- running them ---- */
static VkDevice device;
static VkQueue queue;
static VkPhysicalDeviceMemoryProperties mp;
static VkRenderPass passes[3][1 + DEPTHS][2][2]; /* colours, depth image, whether they are cleared */
static VkPipelineLayout layout;
static VkCommandPool cpool;
static VkCommandBuffer cmds[MAX_ITEMS + 2];
static VkCommandBuffer seconds[2 * MAX_ITEMS];
static uint32_t nseconds, secondary;
static VkFence fence;
static VkEvent events[EVENTS];
static VkQueryPool queries;
static VkDescriptorSet sets[MAX_ITEMS * MAX_DRAWS];
static VkSampler sampler;
static bool push, init_wait, small_fill;
static PFN_vkCmdPushDescriptorSetKHR push_set;
static VkBuffer cellbuf[2], idle, logs, readback;
static VkDeviceAddress celladdr[2];
static uint32_t *log_map, *read_map;
static VkImage images[IMAGES + DEPTHS], idle_image;
static VkImageView views[IMAGES + DEPTHS], depth_views[DEPTHS], idle_view; /* of depth images: to read, and as attachments */
static VkFramebuffer fbs[TARGETS + 1][TARGETS + 1][1 + DEPTHS];
static VkPipeline graphics_pipes[2 * 10 * 2][2 * (K_DEPTH + 1)][3][1 + DEPTHS][3], compute_pipes[(K_DEPTH + 1) * 3];
static const VkFormat depth_format[DEPTHS] = {VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D32_SFLOAT};
#define DEPTH_ASPECTS(i) (VK_IMAGE_ASPECT_DEPTH_BIT | ((i) ? 0 : VK_IMAGE_ASPECT_STENCIL_BIT))
#define ASPECTS(i) ((i) < IMAGES ? VK_IMAGE_ASPECT_COLOR_BIT : DEPTH_ASPECTS((i) - IMAGES)) /* of images[i] */

static uint64_t cell_base(int c) { return (uint64_t)(c / 2) * CELL; }
static uint64_t cell_at(int c) { return cell_base(c) + CELL - PLACE; }
static int32_t spot_x(int s) { return s % 16 * (SPAN / 16) + 5; }
static int32_t spot_y(int s) { return s / 16 * (SPAN / 16) + 9; }

static VkDeviceMemory
memory(const VkMemoryRequirements *mr, bool host, bool address)
{
   const VkMemoryPropertyFlags want = host ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT :
                                             VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
   uint32_t t = 0;
   while (t + 1 < mp.memoryTypeCount && (!(mr->memoryTypeBits & (1u << t)) || (mp.memoryTypes[t].propertyFlags & want) != want))
      t++;
   VkMemoryAllocateFlagsInfo fl = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO,
      .flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT};
   VkMemoryAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .pNext = address ? &fl : NULL,
      .allocationSize = mr->size, .memoryTypeIndex = t};
   VkDeviceMemory m;
   CHECK(vkAllocateMemory(device, &ai, NULL, &m));
   return m;
}
static VkBuffer
buffer(VkDeviceSize size, VkBufferUsageFlags usage, void **map)
{
   VkBufferCreateInfo bci = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size, .usage = usage};
   VkMemoryRequirements mr;
   VkBuffer b;
   CHECK(vkCreateBuffer(device, &bci, NULL, &b));
   vkGetBufferMemoryRequirements(device, b, &mr);
   VkDeviceMemory m = memory(&mr, map != NULL, usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT);
   CHECK(vkBindBufferMemory(device, b, m, 0));
   if (map) CHECK(vkMapMemory(device, m, 0, size, 0, map));
   return b;
}
static VkImage
image(uint32_t span, VkImageUsageFlags usage, VkImageView *view)
{
   VkImageCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D,
      .format = VK_FORMAT_R32_UINT, .extent = {span, span, 1}, .mipLevels = 1, .arrayLayers = 1,
      .samples = VK_SAMPLE_COUNT_1_BIT, .tiling = VK_IMAGE_TILING_OPTIMAL,
      .usage = usage | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
   VkMemoryRequirements mr;
   VkImage im;
   CHECK(vkCreateImage(device, &ici, NULL, &im));
   vkGetImageMemoryRequirements(device, im, &mr);
   CHECK(vkBindImageMemory(device, im, memory(&mr, false, false), 0));
   VkImageViewCreateInfo vci = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im,
      .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = VK_FORMAT_R32_UINT,
      .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
   CHECK(vkCreateImageView(device, &vci, NULL, view));
   return im;
}

static VkImage
depth_image(int i, VkImageView *read, VkImageView *attach)
{
   VkImageCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D,
      .format = depth_format[i], .extent = {SPAN, SPAN, 1}, .mipLevels = 1, .arrayLayers = 1,
      .samples = VK_SAMPLE_COUNT_1_BIT, .tiling = VK_IMAGE_TILING_OPTIMAL,
      .usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
               VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
   VkMemoryRequirements mr;
   VkImage im;
   CHECK(vkCreateImage(device, &ici, NULL, &im));
   vkGetImageMemoryRequirements(device, im, &mr);
   CHECK(vkBindImageMemory(device, im, memory(&mr, false, false), 0));
   VkImageViewCreateInfo vci = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im,
      .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = depth_format[i],
      .subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1}};
   CHECK(vkCreateImageView(device, &vci, NULL, read));
   vci.subresourceRange.aspectMask = DEPTH_ASPECTS(i);
   CHECK(vkCreateImageView(device, &vci, NULL, attach));
   return im;
}

/* A copy of depth image i as a value. */
static uint32_t
undepth(int i, uint32_t raw)
{
   float f;
   memcpy(&f, &raw, 4);
   const double d = i ? f : (raw & 0xffffff) / 16777215.0;
   return (uint32_t)(d * 65535.0 + 0.5);
}

static VkRenderPass
pass_of(int colours, int depth, bool clear, bool depth_clear)
{
   VkRenderPass *p = &passes[colours][depth][clear][depth_clear];
   if (*p) return *p;
   VkAttachmentDescription att[3];
   const VkAttachmentReference ref[3] = {{0, VK_IMAGE_LAYOUT_GENERAL}, {1, VK_IMAGE_LAYOUT_GENERAL}, {colours, VK_IMAGE_LAYOUT_GENERAL}};
   for (int i = 0; i < colours + (depth > 0); i++) {
      const VkAttachmentLoadOp load = (i < colours ? clear : depth_clear) ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
      const bool stencil = i == colours && depth == 1;
      att[i] = (VkAttachmentDescription){.format = i < colours ? VK_FORMAT_R32_UINT : depth_format[depth - 1],
         .samples = VK_SAMPLE_COUNT_1_BIT, .loadOp = load, .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
         .stencilLoadOp = stencil ? load : VK_ATTACHMENT_LOAD_OP_DONT_CARE,
         .stencilStoreOp = stencil ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE,
         .initialLayout = VK_IMAGE_LAYOUT_GENERAL, .finalLayout = VK_IMAGE_LAYOUT_GENERAL};
   }
   VkSubpassDescription sub = {.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS, .colorAttachmentCount = colours,
      .pColorAttachments = ref, .pDepthStencilAttachment = depth ? &ref[2] : NULL};
   VkRenderPassCreateInfo rpi = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, .attachmentCount = colours + (depth > 0),
      .pAttachments = att, .subpassCount = 1, .pSubpasses = &sub};
   CHECK(vkCreateRenderPass(device, &rpi, NULL, p));
   return *p;
}
#define COLOURS(it) (((it)->spot ? 0 : 1) + ((it)->src ? 1 : 0))
#define DEPTH_OF(it) ((it)->dstk ? 1 + (it)->dst - DEPTH0 : 0)
static VkFramebuffer
fb_of(const Item *it)
{
   VkFramebuffer *f = &fbs[it->spot ? 0 : 1 + it->target][it->src][DEPTH_OF(it)];
   if (*f) return *f;
   VkImageView v[3];
   uint32_t n = 0;
   if (!it->spot) v[n++] = views[it->target];
   if (it->src) v[n++] = views[it->src - 1];
   if (it->dstk) v[n++] = depth_views[it->dst - DEPTH0];
   VkFramebufferCreateInfo fci = {.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
      .renderPass = pass_of(COLOURS(it), DEPTH_OF(it), false, false),
      .attachmentCount = n, .pAttachments = v, .width = SPAN, .height = SPAN, .layers = 1};
   CHECK(vkCreateFramebuffer(device, &fci, NULL, f));
   return *f;
}

static VkShaderModule
module(int kind, int src, int dst, int pos)
{
   static VkShaderModule made[sizeof(spvs) / sizeof(spvs[0])];
   for (size_t i = 0; i < sizeof(spvs) / sizeof(spvs[0]); i++) {
      const Spv *s = &spvs[i];
      if (s->kind != kind || s->src != src || s->dst != dst || s->pos != pos) continue;
      if (!made[i]) {
         VkShaderModuleCreateInfo smi = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
            .codeSize = s->size, .pCode = s->code};
         CHECK(vkCreateShaderModule(device, &smi, NULL, &made[i]));
      }
      return made[i];
   }
   fprintf(stderr, "no shader %d %d %d %d\n", kind, src, dst, pos);
   exit(1);
}
static VkPipeline
compute_pipe(int src, int dst)
{
   VkPipeline *p = &compute_pipes[src * 3 + dst];
   if (*p) return *p;
   VkComputePipelineCreateInfo cpi = {.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
      .stage = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT,
                .module = module(0, src, dst, 0), .pName = "main"}, .layout = layout};
   CHECK(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &cpi, NULL, p));
   return *p;
}
static VkPipeline
graphics_pipe(const Draw *d, int colours, int depth)
{
   const int vk = d->vsrc == K_IND ? K_INDEX : d->vsrc, vi_ = vk == K_DEPTH ? K_VARYING : vk;
   VkPipeline *p = &graphics_pipes[vi_ * 4 + d->vst * 2 + d->pos][d->fsrc * 2 + d->fst][colours][depth][d->z];
   if (*p) return *p;
   VkPipelineShaderStageCreateInfo stages[2] = {
      {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT,
       .module = module(1, vk, d->vst, d->pos), .pName = "main"},
      {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
       .module = module(2, d->fsrc, d->fst, colours == 2), .pName = "main"}};
   const uint32_t vb = vk == K_ATTR;
   VkVertexInputBindingDescription vbd = {0, 4, VK_VERTEX_INPUT_RATE_INSTANCE};
   VkVertexInputAttributeDescription vad = {0, 0, VK_FORMAT_R32_UINT, 0};
   VkPipelineVertexInputStateCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
      .vertexBindingDescriptionCount = vb, .pVertexBindingDescriptions = &vbd,
      .vertexAttributeDescriptionCount = vb, .pVertexAttributeDescriptions = &vad};
   VkPipelineInputAssemblyStateCreateInfo ia = {.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
      .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
   VkPipelineViewportStateCreateInfo vp = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
      .viewportCount = 1, .scissorCount = 1};
   VkPipelineRasterizationStateCreateInfo rs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
      .polygonMode = VK_POLYGON_MODE_FILL, .lineWidth = 1.0f};
   VkPipelineMultisampleStateCreateInfo ms = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
      .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
   VkPipelineDepthStencilStateCreateInfo zs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
      .depthTestEnable = d->z != 0, .depthWriteEnable = d->z == 1,
      .depthCompareOp = d->z == 2 ? VK_COMPARE_OP_EQUAL : VK_COMPARE_OP_ALWAYS};
   VkPipelineColorBlendAttachmentState ba[2] = {{.colorWriteMask = 0xf}, {.colorWriteMask = 0xf}};
   VkPipelineColorBlendStateCreateInfo cb = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
      .attachmentCount = colours, .pAttachments = ba};
   VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
   VkPipelineDynamicStateCreateInfo ds = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
      .dynamicStateCount = 2, .pDynamicStates = dyn};
   VkGraphicsPipelineCreateInfo gpi = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
      .stageCount = 2, .pStages = stages, .pVertexInputState = &vi, .pInputAssemblyState = &ia,
      .pViewportState = &vp, .pRasterizationState = &rs, .pMultisampleState = &ms, .pColorBlendState = &cb,
      .pDepthStencilState = depth ? &zs : NULL,
      .pDynamicState = &ds, .layout = layout, .renderPass = pass_of(colours, depth, false, false)};
   CHECK(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &gpi, NULL, p));
   return *p;
}

typedef struct { uint32_t value, vs_iters, iters, magic, expect, slot; int32_t from[2], to[2]; uint32_t addr[2]; float z; } Push;

/* Descriptors and push constants of one dispatch or draw. What it does not use points at something idle. */
static void
bind(VkCommandBuffer cmd, VkPipelineBindPoint point, VkDescriptorSet set, int kind, int res, int store_cell, int store_image, Push *pc)
{
   const bool cell = kind != K_NONE && kind != K_VARYING && kind != K_TEX && kind != K_DEPTH;
   const bool ubo = kind == K_UBO || kind == K_UBO0, ssbo = kind == K_SSBO || kind == K_SSBO0;
   VkDescriptorBufferInfo bi[4] = {{idle, 0, 64}, {idle, 0, 64}, {idle, 0, 64}, {logs, 0, VK_WHOLE_SIZE}};
   VkDescriptorImageInfo ii[2] = {{sampler, idle_view, VK_IMAGE_LAYOUT_GENERAL}, {sampler, idle_view, VK_IMAGE_LAYOUT_GENERAL}};
   if (ssbo) bi[0] = (VkDescriptorBufferInfo){cellbuf[res & 1], cell_at(res), 64};
   if (ubo) bi[1] = (VkDescriptorBufferInfo){cellbuf[res & 1], cell_at(res), 64};
   if (store_cell >= 0) bi[2] = (VkDescriptorBufferInfo){cellbuf[store_cell & 1], cell_at(store_cell), 64};
   if (kind == K_TEX || kind == K_DEPTH) ii[0].imageView = views[res - CELLS];
   if (store_image >= 0) ii[1].imageView = views[store_image];
   if (cell) {
      const VkDeviceAddress a = celladdr[res & 1] + cell_at(res);
      pc->addr[0] = (uint32_t)a; pc->addr[1] = (uint32_t)(a >> 32);
   }
   VkWriteDescriptorSet w[6];
   static const VkDescriptorType types[6] = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
      VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
      VK_DESCRIPTOR_TYPE_STORAGE_IMAGE};
   for (int i = 0; i < 6; i++)
      w[i] = (VkWriteDescriptorSet){.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .dstBinding = i,
         .descriptorCount = 1, .descriptorType = types[i], .pBufferInfo = i < 4 ? &bi[i] : NULL,
         .pImageInfo = i >= 4 ? &ii[i - 4] : NULL};
   if (push) {
      push_set(cmd, point, layout, 0, 6, w);
   } else {
      vkUpdateDescriptorSets(device, 6, w, 0, NULL);
      vkCmdBindDescriptorSets(cmd, point, layout, 0, 1, &set, 0, NULL);
   }
   vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_ALL, 0, sizeof(*pc), pc);
}

static VkPipelineStageFlags
stage_flags(uint32_t s, uint32_t access, bool ends, VkPipelineStageFlags end)
{
   VkPipelineStageFlags f = 0;
   if (s == S_ALL) return ends && !access ? end : VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
   if ((s & S_GFX) == S_GFX) { f = VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT; s &= ~S_GFX; }
   for (int i = 0; i < ST_COUNT; i++)
      if (s & (1u << i)) f |= stbit[i];
   return f;
}
static void
record_barrier(VkCommandBuffer cmd, const Bar *b, int type, VkEvent ev)
{
   const VkPipelineStageFlags src = stage_flags(b->src, b->sa, b->ends && type == I_BAR, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT),
                              dst = stage_flags(b->dst, b->da, b->ends && type == I_BAR, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT);
   VkMemoryBarrier m = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = b->sa, .dstAccessMask = b->da};
   VkMemoryBarrier2 m2 = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, .srcStageMask = src, .srcAccessMask = b->sa,
      .dstStageMask = dst, .dstAccessMask = b->da};
   VkBufferMemoryBarrier bb[CELLS]; VkBufferMemoryBarrier2 bb2[CELLS];
   VkImageMemoryBarrier ib[IMAGES + DEPTHS]; VkImageMemoryBarrier2 ib2[IMAGES + DEPTHS];
   uint32_t nm = !b->res && (b->sa || b->da), nb = 0, ni = 0;
   for (int i = 0; i < RES; i++) {
      if (!(b->res >> i & 1)) continue;
      const VkImageSubresourceRange all = {ASPECTS(i - CELLS), 0, 1, 0, 1};
      if (i < CELLS) {
         bb[nb] = (VkBufferMemoryBarrier){VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER, NULL, b->sa, b->da,
            VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, cellbuf[i & 1], cell_base(i), CELL};
         bb2[nb++] = (VkBufferMemoryBarrier2){VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2, NULL, src, b->sa, dst, b->da,
            VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, cellbuf[i & 1], cell_base(i), CELL};
      } else {
         ib[ni] = (VkImageMemoryBarrier){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL, b->sa, b->da, VK_IMAGE_LAYOUT_GENERAL,
            VK_IMAGE_LAYOUT_GENERAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, images[i - CELLS], all};
         ib2[ni++] = (VkImageMemoryBarrier2){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, NULL, src, b->sa, dst, b->da,
            VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
            images[i - CELLS], all};
      }
   }
   /* With no access at all the memory barrier still names the stages for vkCmdPipelineBarrier2. */
   VkDependencyInfo di = {.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .memoryBarrierCount = !b->res, .pMemoryBarriers = &m2,
      .bufferMemoryBarrierCount = nb, .pBufferMemoryBarriers = bb2, .imageMemoryBarrierCount = ni, .pImageMemoryBarriers = ib2};
   if (type == I_BAR) {
      if (b->legacy) vkCmdPipelineBarrier(cmd, src, dst, 0, nm, &m, nb, bb, ni, ib);
      else vkCmdPipelineBarrier2KHR(cmd, &di);
   } else if (type == I_SET) {
      if (b->legacy) vkCmdSetEvent(cmd, ev, src);
      else vkCmdSetEvent2KHR(cmd, ev, &di);
   } else {
      if (b->legacy) vkCmdWaitEvents(cmd, 1, &ev, src, dst, nm, &m, 0, NULL, 0, NULL);
      else vkCmdWaitEvents2KHR(cmd, 1, &ev, &di);
   }
}
static void
full_barrier(VkCommandBuffer cmd, VkPipelineStageFlags dst, VkAccessFlags da)
{
   VkMemoryBarrier m = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = A_MR | A_MW, .dstAccessMask = da};
   vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, dst, 0, 1, &m, 0, NULL, 0, NULL);
}

static void
make_cell(uint32_t *w, uint32_t v)
{
   memset(w, 0, 64);
   w[0] = 3 * v; w[1] = 3 * v + 1; w[2] = 3 * v + 2; w[4] = 3; w[5] = 1; w[6] = 3 * v; w[8] = v;
   w[12] = GROUPS(v); w[13] = w[14] = 1;
}
static void
record_copy(VkCommandBuffer cmd, const Item *it)
{
   const VkImageSubresourceLayers sub = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
   const VkExtent3D one = {1, 1, 1};
   const VkOffset3D from = {spot_x(it->spot), spot_y(it->spot), 0}, to = {spot_x(it->dspot), spot_y(it->dspot), 0};
   const VkImageLayout ly = VK_IMAGE_LAYOUT_GENERAL;
   uint32_t w[16];
   switch (it->kind) {
   case C_CELL: case C_CELL_LONG: {
      const bool all = it->kind == C_CELL_LONG;
      VkBufferCopy r = {all ? cell_base(it->src) : cell_at(it->src), all ? cell_base(it->dst) : cell_at(it->dst), all ? CELL : 64};
      vkCmdCopyBuffer(cmd, cellbuf[it->src & 1], cellbuf[it->dst & 1], 1, &r);
      break; }
   case C_LOG: {
      VkBufferCopy r = {cell_at(it->src) + 32, it->slot * 4, 4};
      vkCmdCopyBuffer(cmd, cellbuf[it->src & 1], logs, 1, &r);
      break; }
   case C_TO_IMG: {
      VkBufferImageCopy r = {.bufferOffset = cell_at(it->src) + 32, .imageSubresource = sub, .imageOffset = to, .imageExtent = one};
      vkCmdCopyBufferToImage(cmd, cellbuf[it->src & 1], images[it->dst - CELLS], ly, 1, &r);
      break; }
   case C_IMG_LOG: case C_DEPTH_LOG: {
      VkBufferImageCopy r = {.bufferOffset = it->slot * 4,
         .imageSubresource = {it->kind == C_IMG_LOG ? VK_IMAGE_ASPECT_COLOR_BIT : VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1}, .imageOffset = from, .imageExtent = one};
      vkCmdCopyImageToBuffer(cmd, images[it->src - CELLS], ly, logs, 1, &r);
      break; }
   case C_IMG: {
      VkImageCopy r = {sub, from, sub, to, one};
      vkCmdCopyImage(cmd, images[it->src - CELLS], ly, images[it->dst - CELLS], ly, 1, &r);
      break; }
   case C_FILL:
      if (small_fill)
         for (int i = 0; i < PLACE; i += 32) vkCmdFillBuffer(cmd, cellbuf[it->dst & 1], cell_at(it->dst) + i, 32, it->value);
      else
         vkCmdFillBuffer(cmd, cellbuf[it->dst & 1], cell_base(it->dst), CELL, it->value);
      break;
   case C_UPDATE: make_cell(w, it->value); vkCmdUpdateBuffer(cmd, cellbuf[it->dst & 1], cell_at(it->dst), 64, w); break;
   case C_CLEAR: {
      const VkClearColorValue c = {.uint32 = {it->value}};
      const VkImageSubresourceRange all = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      vkCmdClearColorImage(cmd, images[it->dst - CELLS], ly, &c, 1, &all);
      break; }
   case C_DEPTH_CLEAR: {
      const VkClearDepthStencilValue c = {DV(it->value) / 65535.0f, 0};
      const VkImageSubresourceRange all = {ASPECTS(it->dst - CELLS), 0, 1, 0, 1};
      vkCmdClearDepthStencilImage(cmd, images[it->dst - CELLS], ly, &c, 1, &all);
      break; }
   case C_QUERY:
      vkCmdCopyQueryPoolResults(cmd, queries, it->query, 1, logs, it->slot * 4, 4, VK_QUERY_RESULT_WAIT_BIT);
      break;
   }
}
static VkCommandBuffer
second_begin(const Item *pass)
{
   VkCommandBufferInheritanceInfo ii = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO};
   VkCommandBufferBeginInfo bi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, .pInheritanceInfo = &ii};
   if (pass) {
      bi.flags |= VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT;
      ii.renderPass = pass_of(COLOURS(pass), DEPTH_OF(pass), pass->kind, pass->dstk == 2);
      ii.framebuffer = fb_of(pass);
   }
   CHECK(vkBeginCommandBuffer(seconds[nseconds], &bi));
   return seconds[nseconds++];
}
static void
second_end(VkCommandBuffer primary, VkCommandBuffer cmd)
{
   CHECK(vkEndCommandBuffer(cmd));
   vkCmdExecuteCommands(primary, 1, &cmd);
}
static void
record_pass(VkCommandBuffer cmd, const Item *it, const Model *m, VkDescriptorSet *set, bool apart)
{
   const int colours = COLOURS(it), depth = DEPTH_OF(it);
   VkClearValue clear[3];
   int a[4];
   area(it, a);
   const int step = SPAN / 16;
   for (int i = 0; i < 3; i++) {
      if (i < colours) clear[i] = (VkClearValue){.color.uint32 = {it->value}};
      else clear[i] = (VkClearValue){.depthStencil = {DV(it->value) / 65535.0f, 0}};
   }
   VkRenderPassBeginInfo rbi = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
      .renderPass = pass_of(colours, depth, it->kind, it->dstk == 2), .framebuffer = fb_of(it),
      .renderArea = {{a[0] * step, a[1] * step}, {a[2] * step, a[3] * step}}, .clearValueCount = it->dstk == 2 ? colours + 1 : it->kind ? colours : 0,
      .pClearValues = clear};
   const VkCommandBuffer outer = cmd;
   vkCmdBeginRenderPass(cmd, &rbi, apart ? VK_SUBPASS_CONTENTS_SECONDARY_COMMAND_BUFFERS : VK_SUBPASS_CONTENTS_INLINE);
   if (apart) cmd = second_begin(it);
   for (int i = 0; i < it->ndraws; i++) {
      const Draw *d = &it->d[i];
      const bool vread = d->vsrc != K_NONE;
      const int kind = vread ? d->vsrc : d->fsrc;
      /* The pass leaves alone what it reads, so this is what was there before it. */
      Push pc = {.magic = MAGIC, .value = d->value, .vs_iters = d->vs_iters, .iters = d->fs_iters,
                 .expect = vread ? m->r[d->res].value[d->res < CELLS ? 0 : d->spot] : 0,
                 .from = {spot_x(d->spot), spot_y(d->spot)}};
      uint32_t at = DV(d->value);
      if (d->z == 2) {
         at = it->dstk == 2 ? DV(it->value) : m->r[it->dst].value[d->out];
         for (int k = 0; k < i; k++) if (it->d[k].z == 1 && it->d[k].out == d->out) at = DV(it->d[k].value);
      }
      if (d->z) pc.z = at / 65535.0f;
      VkViewport vp = {spot_x(d->out), spot_y(d->out), 1, 1, 0, 1};
      VkRect2D sc = {{spot_x(d->out), spot_y(d->out)}, {1, 1}};
      vkCmdSetViewport(cmd, 0, 1, &vp);
      vkCmdSetScissor(cmd, 0, 1, &sc);
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, graphics_pipe(d, colours, depth));
      bind(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, set[i], kind, d->res, d->vst || d->fst ? d->dst : -1, -1, &pc);
      if (d->query >= 0) vkCmdBeginQuery(cmd, queries, d->query, 0);
      const VkBuffer b = cellbuf[d->res & 1];
      if (d->vsrc == K_ATTR) {
         const VkDeviceSize off = cell_at(d->res) + 32;
         vkCmdBindVertexBuffers(cmd, 0, 1, &b, &off);
      }
      if (d->vsrc == K_INDEX) {
         vkCmdBindIndexBuffer(cmd, b, cell_at(d->res), VK_INDEX_TYPE_UINT32);
         vkCmdDrawIndexed(cmd, 3, 1, 0, 0, 0);
      } else if (d->vsrc == K_IND) {
         vkCmdDrawIndirect(cmd, b, cell_at(d->res) + 16, 1, 16);
      } else {
         vkCmdDraw(cmd, 3, 1, 0, 0);
      }
      if (d->query >= 0) vkCmdEndQuery(cmd, queries, d->query);
   }
   if (apart) second_end(outer, cmd);
   vkCmdEndRenderPass(outer);
}

static void
submit(uint32_t first, uint32_t end, VkFence f)
{
   VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = end - first, .pCommandBuffers = &cmds[first]};
   CHECK(vkQueueSubmit(queue, 1, &si, f));
}

/* Runs a program and compares; the number of wrong values. */
static int
run(const Item *its, int n, bool tell)
{
   static Model m;
   const VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
   uint32_t cur = 0, sent = 0;
   VkCommandBuffer cmd = cmds[0];
   nseconds = 0;

   model_init(&m, 1);
   memset(log_map, 0, SLOTS * 4);
   for (int e = 0; e < EVENTS; e++) CHECK(vkResetEvent(device, events[e]));
   CHECK(vkResetCommandPool(device, cpool, 0));
   CHECK(vkBeginCommandBuffer(cmd, &begin));
   vkCmdResetQueryPool(cmd, queries, 0, QUERIES);
   full_barrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, A_MR | A_MW);
   for (int i = 0; i < CELLS; i++) {
      uint32_t w[16];
      make_cell(w, 1 + i);
      vkCmdUpdateBuffer(cmd, cellbuf[i & 1], cell_at(i), 64, w);
   }
   for (int i = 0; i < IMAGES; i++) {
      VkClearColorValue c = {.uint32 = {1 + CELLS}};
      VkImageSubresourceRange all = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      vkCmdClearColorImage(cmd, images[i], VK_IMAGE_LAYOUT_GENERAL, &c, 1, &all);
   }
   for (int i = IMAGES; depths && i < IMAGES + DEPTHS; i++) {
      const VkClearDepthStencilValue c = {(1 + CELLS) / 65535.0f, 0};
      VkImageSubresourceRange all = {ASPECTS(i), 0, 1, 0, 1};
      vkCmdClearDepthStencilImage(cmd, images[i], VK_IMAGE_LAYOUT_GENERAL, &c, 1, &all);
   }
   full_barrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, A_MR | A_MW);
   CHECK(vkEndCommandBuffer(cmd));
   cmd = cmds[++cur];
   if (init_wait) {
      submit(0, 1, fence);
      CHECK(vkWaitForFences(device, 1, &fence, VK_TRUE, 10000000000ull));
      CHECK(vkResetFences(device, 1, &fence));
      sent = 1;
   }
   CHECK(vkBeginCommandBuffer(cmd, &begin));

   for (int i = 0; i < n; i++) {
      const Item *it = &its[i];
      VkDescriptorSet *set = &sets[i * MAX_DRAWS];
      switch (it->type) {
      case I_CS: {
         Push pc = {.magic = MAGIC, .value = it->value, .iters = it->iters, .slot = it->slot, .from = {spot_x(it->spot), spot_y(it->spot)},
                    .to = {spot_x(it->dspot), spot_y(it->dspot)}};
         vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, compute_pipe(it->kind, it->dstk));
         bind(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, set[0], it->kind, it->src, it->dstk == 1 ? it->dst : -1,
              it->dstk == 2 ? it->dst - CELLS : -1, &pc);
         if (it->kind == K_IND) vkCmdDispatchIndirect(cmd, cellbuf[it->src & 1], cell_at(it->src) + 48);
         else vkCmdDispatch(cmd, 1, 1, 1);
         break; }
      case I_COPY: record_copy(cmd, it); break;
      case I_PASS: record_pass(cmd, it, &m, set, (secondary & 2) && cmd == cmds[cur]); break;
      case I_CUT:
         if ((secondary & 1) && !it->submit) {
            if (cmd == cmds[cur]) { cmd = second_begin(NULL); }
            else { second_end(cmds[cur], cmd); cmd = cmds[cur]; }
            break;
         }
         if (cmd != cmds[cur]) { second_end(cmds[cur], cmd); cmd = cmds[cur]; }
         CHECK(vkEndCommandBuffer(cmd));
         cmd = cmds[++cur];
         if (it->submit) { submit(sent, cur, VK_NULL_HANDLE); sent = cur; }
         CHECK(vkBeginCommandBuffer(cmd, &begin));
         break;
      case I_RESET: {
         const VkPipelineStageFlags at = stage_flags(it->b.dst, 1, false, 0);
         if (it->b.legacy) vkCmdResetEvent(cmd, events[it->ev], at);
         else vkCmdResetEvent2KHR(cmd, events[it->ev], at);
         break; }
      default: record_barrier(cmd, &it->b, it->type, events[it->ev]);
      }
      if (!model_item(&m, it)) { fprintf(stderr, "invalid program\n"); exit(1); }
   }
   if (cmd != cmds[cur]) { second_end(cmds[cur], cmd); cmd = cmds[cur]; }
   full_barrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, A_MR | A_MW);
   for (int i = 0; i < CELLS; i++) {
      VkBufferCopy r = {cell_at(i) + 32, i * 4, 4};
      vkCmdCopyBuffer(cmd, cellbuf[i & 1], readback, 1, &r);
   }
   for (int i = 0; i < (depths ? IMAGES + DEPTHS : IMAGES); i++) {
      VkBufferImageCopy r = {.bufferOffset = 256 + (uint64_t)i * SPAN * SPAN * 4,
         .imageSubresource = {ASPECTS(i) & ~VK_IMAGE_ASPECT_STENCIL_BIT, 0, 0, 1}, .imageExtent = {SPAN, SPAN, 1}};
      vkCmdCopyImageToBuffer(cmd, images[i], VK_IMAGE_LAYOUT_GENERAL, readback, 1, &r);
   }
   full_barrier(cmd, VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_READ_BIT);
   CHECK(vkEndCommandBuffer(cmd));
   submit(sent, cur + 1, fence);
   VkResult r = vkWaitForFences(device, 1, &fence, VK_TRUE, 10000000000ull);
   if (r != VK_SUCCESS) { printf("no end: vkWaitForFences %d\n", r); print_program(its, n); exit(3); }
   CHECK(vkResetFences(device, 1, &fence));

   int bad = 0;
   for (int i = 0; i < SLOTS; i++) {
      const uint32_t got = m.has_log[i] > 1 ? undepth(m.has_log[i] - 2, log_map[i]) : log_map[i];
      if (!m.has_log[i] || got == m.log[i]) continue;
      /* The only value of 1 to be read is what a query without VK_QUERY_CONTROL_PRECISE_BIT gives, or cell 0 untouched. */
      if (m.log[i] == 1 && got && got < 1 + CELLS) continue;
      if (tell && bad < 8) printf("  log %d: got %u, want %u\n", i, got, m.log[i]);
      bad++;
   }
   for (int i = 0; i < (depths ? RES : DEPTH0); i++) {
      for (int s = 0; s < (i < CELLS ? 1 : SPOTS); s++) {
         uint32_t got = i < CELLS ? read_map[i] : read_map[64 + (i - CELLS) * SPAN * SPAN + spot_y(s) * SPAN + spot_x(s)];
         if (i >= DEPTH0) got = undepth(i - DEPTH0, got);
         if (got == m.r[i].value[s]) continue;
         if (tell && bad < 8) { printf("  "); print_res(i, s); printf(" at the end: got %u, want %u\n", got, m.r[i].value[s]); }
         bad++;
      }
   }
   return bad;
}

/* ---- cutting a failing program down ---- */
static bool
valid(const Item *its, int n)
{
   model_init(&scratch, 1);
   for (int i = 0; i < n; i++)
      if (!model_item(&scratch, &its[i])) return false;
   return true;
}
static int tries;
static const char *save;
static bool
fails(const Item *its, int n)
{
   if (!valid(its, n)) return false;
   for (int t = 0; t < tries; t++)
      if (run(its, n, false)) return true;
   return false;
}
static void
shrink(uint32_t seed)
{
   static Item a[MAX_ITEMS], b[MAX_ITEMS];
   int n = g.n, seen = 0;
   memcpy(a, g.it, sizeof(a));
   for (int t = 0; t < 10; t++) seen += run(a, n, false) != 0;
   printf("seed %u: wrong again %d of 10 times\n", seed, seen);
   if (!seen) return;
   tries = seen >= 8 ? 4 : seen >= 4 ? 8 : 25;
   for (int size = n / 2; size; size = size > 1 ? size / 2 : 0) {
      for (int at = n - size; at >= 0; at -= size) {
         memcpy(b, a, at * sizeof(Item));
         memcpy(b + at, a + at + size, (n - at - size) * sizeof(Item));
         if (fails(b, n - size)) { n -= size; memcpy(a, b, n * sizeof(Item)); if (at > n) at = n; }
      }
   }
   /* One item at a time until nothing more goes, then draws, then the slow loops. */
   for (bool more = true; more;) {
      more = false;
      for (int at = n - 1; at >= 0; at--) {
         memcpy(b, a, at * sizeof(Item));
         memcpy(b + at, a + at + 1, (n - at - 1) * sizeof(Item));
         if (fails(b, n - 1)) { n--; memcpy(a, b, n * sizeof(Item)); more = true; }
      }
      for (int i = 0; i < n; i++) {
         for (int k = 0; a[i].type == I_PASS && a[i].ndraws > 1 && k < a[i].ndraws; k++) {
            memcpy(b, a, n * sizeof(Item));
            memmove(&b[i].d[k], &b[i].d[k + 1], (MAX_DRAWS - 1 - k) * sizeof(Draw));
            b[i].ndraws--;
            if (fails(b, n)) { memcpy(a, b, n * sizeof(Item)); more = true; k--; }
         }
      }
   }
   for (int i = 0; i < n; i++) {
      memcpy(b, a, n * sizeof(Item));
      b[i].iters = 0;
      for (int k = 0; k < MAX_DRAWS; k++) b[i].d[k].vs_iters = b[i].d[k].fs_iters = 0;
      if ((b[i].type == I_CS || b[i].type == I_PASS) && fails(b, n)) memcpy(a, b, n * sizeof(Item));
   }
   print_program(a, n);
   for (int t = 0; t < 50 && !run(a, n, true); t++) ;
   if (save) {
      char path[512];
      snprintf(path, sizeof(path), "%s/%u.prog", save, seed);
      FILE *f = fopen(path, "wb");
      if (f) { fwrite(a, sizeof(Item), n, f); fclose(f); }
   }
}

int
main(int argc, char **argv)
{
   setvbuf(stdout, NULL, _IOLBF, 0);
   if (argc < 4) { fprintf(stderr, "usage: %s driver.so <first seed> <programs> [items]\n", argv[0]); return 2; }
   const uint32_t first = strtoul(argv[2], NULL, 10), count = strtoul(argv[3], NULL, 10);
   int items = argc > 4 ? atoi(argv[4]) : 60;
   if (items > MAX_ITEMS - 20) items = MAX_ITEMS - 20;
   const char *env = getenv("SYNCFUZZ_SHRINK");
   int shrinks = env ? atoi(env) : 2;
   env = getenv("SYNCFUZZ_DUMP");
   const bool dump = env && atoi(env);
   save = getenv("SYNCFUZZ_SAVE");
   env = getenv("SYNCFUZZ_INITWAIT");
   init_wait = env && atoi(env);
   env = getenv("SYNCFUZZ_RESET");
   reset = env && atoi(env);
   env = getenv("SYNCFUZZ_REPEAT");
   repeat = env && atoi(env);
   env = getenv("SYNCFUZZ_DEPTH");
   depths = env && atoi(env);
   if (depths) stacc[ST_EFT] = stacc[ST_LFT] = A_DEPTH;
   env = getenv("SYNCFUZZ_AREA");
   areas = env && atoi(env);
   env = getenv("SYNCFUZZ_SECONDARY");
   secondary = env ? atoi(env) : 0;
   env = getenv("SYNCFUZZ_PUSH");
   push = env && atoi(env);
   env = getenv("SYNCFUZZ_SMALLFILL");
   small_fill = env && atoi(env);
   env = getenv("SYNCFUZZ_FILL_CHAIN");
   fill_chain = env && atoi(env);
   small_fill |= fill_chain;

   if (!strcmp(argv[1], "-")) { /* no driver: only the generator */
      for (uint32_t s = first; s < first + count; s++) {
         generate(s, items);
         if (!valid(g.it, g.n)) { printf("seed %u invalid\n", s); return 1; }
         if (dump) { printf("seed %u\n", s); print_program(g.it, g.n); }
      }
      return 0;
   }

   void *library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
   if (!library) { fprintf(stderr, "%s\n", dlerror()); return 1; }
   PFN_vkGetInstanceProcAddr get = (PFN_vkGetInstanceProcAddr)dlsym(library, "vk_icdGetInstanceProcAddr");
   PFN_vkCreateInstance create = NULL;
   if (!get) {
      hwvulkan_device_t *hal = NULL;
      hwvulkan_module_t *mod = dlsym(library, HAL_MODULE_INFO_SYM_AS_STR);
      if (!mod || mod->common.methods->open(&mod->common, HWVULKAN_DEVICE_0, (hw_device_t **)&hal)) return 1;
      get = hal->GetInstanceProcAddr;
      create = hal->CreateInstance;
   }
   if (!create) create = (PFN_vkCreateInstance)get(NULL, "vkCreateInstance");
   VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "g2_syncfuzz",
      .apiVersion = VK_API_VERSION_1_2};
   VkInstanceCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
   VkInstance instance;
   CHECK(create(&ici, NULL, &instance));
#define I(n) PFN_##n n = (PFN_##n)get(instance, #n)
   I(vkEnumeratePhysicalDevices); I(vkGetPhysicalDeviceMemoryProperties); I(vkCreateDevice); I(vkGetDeviceProcAddr);
   I(vkGetPhysicalDeviceFeatures);
   uint32_t n = 1;
   VkPhysicalDevice physical;
   VkResult en = vkEnumeratePhysicalDevices(instance, &n, &physical);
   if (en != VK_SUCCESS && en != VK_INCOMPLETE) return 1;
   vkGetPhysicalDeviceMemoryProperties(physical, &mp);
   VkPhysicalDeviceFeatures want = {.vertexPipelineStoresAndAtomics = VK_TRUE, .fragmentStoresAndAtomics = VK_TRUE,
      .robustBufferAccess = VK_TRUE}, has;
   vkGetPhysicalDeviceFeatures(physical, &has);
   if (!has.vertexPipelineStoresAndAtomics) { printf("no stores in vertex shaders here\n"); want.vertexPipelineStoresAndAtomics = VK_FALSE; no_vst = true; }
   float prio = 1.0f;
   VkDeviceQueueCreateInfo qi = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &prio};
   VkPhysicalDeviceSynchronization2FeaturesKHR s2f = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES_KHR, .synchronization2 = VK_TRUE};
   VkPhysicalDeviceBufferDeviceAddressFeatures bda = {.pNext = &s2f,
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES, .bufferDeviceAddress = VK_TRUE};
   const char *exts[2] = {VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME, VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME};
   VkDeviceCreateInfo di = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &bda, .queueCreateInfoCount = 1,
      .pQueueCreateInfos = &qi, .pEnabledFeatures = &want, .enabledExtensionCount = push ? 2 : 1, .ppEnabledExtensionNames = exts};
   CHECK(vkCreateDevice(physical, &di, NULL, &device));
#define F(n) n = (PFN_##n)vkGetDeviceProcAddr(device, #n); if (!n) { fprintf(stderr, "%s missing\n", #n); return 1; }
   FUNCS(F)
#undef F
   if (push) push_set = (PFN_vkCmdPushDescriptorSetKHR)vkGetDeviceProcAddr(device, "vkCmdPushDescriptorSetKHR");
   vkGetDeviceQueue(device, 0, 0, &queue);

   const VkBufferUsageFlags all = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
      VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
      VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
   for (int i = 0; i < 2; i++) {
      cellbuf[i] = buffer(CELLS / 2 * CELL, all, NULL);
      VkBufferDeviceAddressInfo bai = {.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, .buffer = cellbuf[i]};
      celladdr[i] = vkGetBufferDeviceAddress(device, &bai);
   }
   idle = buffer(PLACE, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, NULL);
   logs = buffer(SLOTS * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, (void **)&log_map);
   readback = buffer(256 + (IMAGES + DEPTHS) * SPAN * SPAN * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, (void **)&read_map);

   for (int i = 0; i < IMAGES; i++) {
      images[i] = image(SPAN, (i < TARGETS ? VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT : 0) |
                              (i >= STORAGE_FROM ? VK_IMAGE_USAGE_STORAGE_BIT : 0), &views[i]);
   }
   for (int i = 0; depths && i < DEPTHS; i++) images[IMAGES + i] = depth_image(i, &views[IMAGES + i], &depth_views[i]);
   idle_image = image(16, VK_IMAGE_USAGE_STORAGE_BIT, &idle_view);
   (void)idle_image;

   static const VkDescriptorType types[6] = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
      VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
      VK_DESCRIPTOR_TYPE_STORAGE_IMAGE};
   VkDescriptorSetLayoutBinding binds[6];
   for (uint32_t i = 0; i < 6; i++) binds[i] = (VkDescriptorSetLayoutBinding){i, types[i], 1, VK_SHADER_STAGE_ALL, NULL};
   VkDescriptorSetLayoutCreateInfo sli = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
      .flags = push ? VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR : 0, .bindingCount = 6, .pBindings = binds};
   VkDescriptorSetLayout sl;
   CHECK(vkCreateDescriptorSetLayout(device, &sli, NULL, &sl));
   VkPushConstantRange pcr = {VK_SHADER_STAGE_ALL, 0, sizeof(Push)};
   VkPipelineLayoutCreateInfo pli = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1,
      .pSetLayouts = &sl, .pushConstantRangeCount = 1, .pPushConstantRanges = &pcr};
   CHECK(vkCreatePipelineLayout(device, &pli, NULL, &layout));
   if (!push) {
      const uint32_t c = MAX_ITEMS * MAX_DRAWS;
      VkDescriptorPoolSize ps[4] = {{types[0], 3 * c}, {types[1], c}, {types[4], c}, {types[5], c}};
      VkDescriptorPoolCreateInfo dpi = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = c,
         .poolSizeCount = 4, .pPoolSizes = ps};
      VkDescriptorPool pool;
      CHECK(vkCreateDescriptorPool(device, &dpi, NULL, &pool));
      VkDescriptorSetAllocateInfo dai = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = pool,
         .descriptorSetCount = 1, .pSetLayouts = &sl};
      for (uint32_t i = 0; i < c; i++) CHECK(vkAllocateDescriptorSets(device, &dai, &sets[i]));
   }
   VkSamplerCreateInfo sci = {.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
   CHECK(vkCreateSampler(device, &sci, NULL, &sampler));
   VkCommandPoolCreateInfo cpi = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
   CHECK(vkCreateCommandPool(device, &cpi, NULL, &cpool));
   VkCommandBufferAllocateInfo cai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cpool,
      .commandBufferCount = MAX_ITEMS + 2};
   CHECK(vkAllocateCommandBuffers(device, &cai, cmds));
   cai.level = VK_COMMAND_BUFFER_LEVEL_SECONDARY;
   cai.commandBufferCount = 2 * MAX_ITEMS;
   CHECK(vkAllocateCommandBuffers(device, &cai, seconds));
   VkFenceCreateInfo fi = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
   CHECK(vkCreateFence(device, &fi, NULL, &fence));
   VkEventCreateInfo eci = {.sType = VK_STRUCTURE_TYPE_EVENT_CREATE_INFO};
   for (int i = 0; i < EVENTS; i++) CHECK(vkCreateEvent(device, &eci, NULL, &events[i]));
   VkQueryPoolCreateInfo qpi = {.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_OCCLUSION,
      .queryCount = QUERIES};
   CHECK(vkCreateQueryPool(device, &qpi, NULL, &queries));

   /* The images start out undefined. */
   const VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
   CHECK(vkBeginCommandBuffer(cmds[0], &begin));
   for (int i = 0; i <= IMAGES + DEPTHS; i++) {
      if (i > IMAGES && !depths) break;
      VkImageMemoryBarrier ib = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL, 0, A_MR | A_MW, VK_IMAGE_LAYOUT_UNDEFINED,
         VK_IMAGE_LAYOUT_GENERAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, i < IMAGES ? images[i] : i == IMAGES ? idle_image : images[i - 1],
         {i <= IMAGES ? VK_IMAGE_ASPECT_COLOR_BIT : ASPECTS(i - 1), 0, 1, 0, 1}};
      vkCmdPipelineBarrier(cmds[0], VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &ib);
   }
   CHECK(vkEndCommandBuffer(cmds[0]));
   submit(0, 1, fence);
   CHECK(vkWaitForFences(device, 1, &fence, VK_TRUE, 10000000000ull));
   CHECK(vkResetFences(device, 1, &fence));

   uint32_t bad = 0;
   if (argv[2][0] == '@') {
      FILE *f = fopen(argv[2] + 1, "rb");
      if (!f) { fprintf(stderr, "cannot open %s\n", argv[2] + 1); return 1; }
      g.n = fread(g.it, sizeof(Item), MAX_ITEMS, f);
      fclose(f);
      if (!g.n || !valid(g.it, g.n)) { fprintf(stderr, "not a program\n"); return 1; }
      print_program(g.it, g.n);
      for (uint32_t i = 0; i < count; i++) bad += run(g.it, g.n, true) != 0;
      printf("SYNCFUZZ_RESULT programs=%u bad=%u\n", count, bad);
      return bad ? 1 : 0;
   }
   struct timespec t0, t1;
   clock_gettime(CLOCK_MONOTONIC, &t0);
   for (uint32_t s = first; s < first + count; s++) {
      generate(s, items);
      if (dump) { printf("seed %u\n", s); print_program(g.it, g.n); }
      const int wrong = run(g.it, g.n, false);
      if (wrong) {
         if (bad++ < 20) printf("seed %u: %d wrong\n", s, wrong);
         if (shrinks > 0) { shrinks--; shrink(s); }
      }
      clock_gettime(CLOCK_MONOTONIC, &t1);
      if (t1.tv_sec - t0.tv_sec >= 20) { t0 = t1; printf("at seed %u, bad=%u\n", s, bad); }
   }
   printf("SYNCFUZZ_RESULT programs=%u bad=%u\n", count, bad);
   return bad ? 1 : 0;
}
