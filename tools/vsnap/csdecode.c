/* csdecode: offline Mali CSF (v15) command-stream decoder for trace_ioctl snapshots.
 *
 * usage: csdecode [-n] <snapshot-dir> <prefix> <ring_va:size[:label]>...
 *   Loads <dir>/<prefix>-maps.jsonl + <dir>/<prefix>-map-N.bin (CPU VA == GPU VA, SAME_VA),
 *   injects every mapping into pandecode, and runs Mesa's v15 CS interpreter on each ring
 *   from offset 0 to the last nonzero instruction (or the given size if smaller).
 *   -n: no shader disassembly. CSDECODE_NO_SRT=1: skip resource tables.
 * Output goes to stdout.
 */
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <setjmp.h>
#include <signal.h>
#include <string.h>

#include "genxml/decode.h"
void pan_disassemble(FILE *fp, const void *code, size_t size, uint64_t gpu_id,
                     bool verbose);

static void *
slurp(const char *path, size_t *size)
{
   FILE *f = fopen(path, "rb");
   if (!f)
      return NULL;
   fseek(f, 0, SEEK_END);
   long n = ftell(f);
   fseek(f, 0, SEEK_SET);
   void *buf = malloc(n ? n : 1);
   if (fread(buf, 1, n, f) != (size_t)n) {
      fclose(f);
      free(buf);
      return NULL;
   }
   fclose(f);
   *size = n;
   return buf;
}

static sigjmp_buf disasm_jmp, interp_jmp;
static volatile sig_atomic_t in_disasm, in_interp;

extern sigjmp_buf csdecode_run_jmp;
extern volatile sig_atomic_t csdecode_in_run;

static void
abort_handler(int sig)
{
   if (csdecode_in_run)
      siglongjmp(csdecode_run_jmp, 1);
   if (in_disasm)
      siglongjmp(disasm_jmp, 1);
   if (in_interp)
      siglongjmp(interp_jmp, 1);
   signal(sig, SIG_DFL);
   raise(sig);
}

static void
disasm_cb(FILE *fp, const void *code, size_t size, uint64_t gpu_id, bool verbose)
{
   if (sigsetjmp(disasm_jmp, 1)) {
      in_disasm = 0;
      fprintf(fp, "\n!!! shader disassembler aborted (assert); raw size %zu\n", size);
      return;
   }
   in_disasm = 1;
   pan_disassemble(fp, code, size, gpu_id, verbose);
   in_disasm = 0;
}

/* Inject one snapshot into a fresh context. Returns NULL if maps file missing. */
static struct pandecode_context *
load_snapshot(const char *dir, const char *prefix, bool disasm, bool verbose)
{
   char path[4096], line[1024];
   snprintf(path, sizeof(path), "%s/%s-maps.jsonl", dir, prefix);
   FILE *maps = fopen(path, "r");
   if (!maps) {
      perror(path);
      return NULL;
   }
   struct pandecode_context *ctx = pandecode_create_context(false);
   ctx->dump_stream = stdout;
   ctx->usermode_queue = true;
   if (disasm)
      pandecode_set_disassemble(ctx, disasm_cb);
   unsigned injected = 0;
   while (fgets(line, sizeof(line), maps)) {
      unsigned index;
      unsigned long long start, end, offset;
      long long copied;
      const char *p;
      if (!(p = strstr(line, "\"index\":")) || sscanf(p, "\"index\":%u", &index) != 1)
         continue;
      if (!(p = strstr(line, "\"start\":\"")) || sscanf(p, "\"start\":\"%llx", &start) != 1)
         continue;
      if (!(p = strstr(line, "\"end\":\"")) || sscanf(p, "\"end\":\"%llx", &end) != 1)
         continue;
      if (!(p = strstr(line, "\"offset\":\"")) || sscanf(p, "\"offset\":\"%llx", &offset) != 1)
         offset = start;
      if (!(p = strstr(line, "\"copied\":")) || sscanf(p, "\"copied\":%lld", &copied) != 1 ||
          copied <= 0)
         continue;
      simple_mtx_lock(&ctx->lock);
      bool dup = pandecode_find_mapped_gpu_mem_containing(ctx, offset) != NULL;
      simple_mtx_unlock(&ctx->lock);
      if (dup) {
         if (verbose)
            printf("# skip map-%u gpu_va=0x%llx cpu=0x%llx: GPU VA already injected (CPU alias)\n",
                   index, offset, start);
         continue;
      }
      snprintf(path, sizeof(path), "%s/%s-map-%u.bin", dir, prefix, index);
      size_t size;
      void *data = slurp(path, &size);
      if (!data)
         continue;
      char name[32];
      snprintf(name, sizeof(name), "map-%u", index);
      /* kbase mmap offset is the GPU VA (== CPU VA for SAME_VA, exec/custom zone differs). */
      pandecode_inject_mmap(ctx, offset, data, size, name);
      if (verbose)
         printf("# inject %s gpu_va=0x%llx cpu=0x%llx size=0x%zx (vma end 0x%llx)\n", name,
                offset, start, size, end);
      injected++;
   }
   fclose(maps);
   printf("# %s: %u mappings injected\n", prefix, injected);
   return ctx;
}

struct ring {
   unsigned long long va;
   unsigned size;
   char label[64];
   unsigned done; /* instructions already decoded from earlier snapshots */
   uint32_t regs[256];
};

/* usage: csdecode [-n] <dir> <prefix>[,<prefix>...] <ring_va:size[:label]>...
 * With several comma-separated prefixes (in kick order), each ring is decoded
 * incrementally: instructions [done, last_nonzero] of snapshot i are decoded against
 * snapshot i's memory, carrying the register file across snapshots. */
int
main(int argc, char **argv)
{
   bool disasm = true;
   int a = 1;
   if (a < argc && !strcmp(argv[a], "-n")) {
      disasm = false;
      a++;
   }
   if (argc - a < 3) {
      fprintf(stderr, "usage: %s [-n] <dir> <prefix>[,prefix...] <ring_va:size[:label]>...\n",
              argv[0]);
      return 2;
   }
   const char *dir = argv[a++];
   char *prefixes = strdup(argv[a++]);

   setvbuf(stdout, NULL, _IOLBF, 0);
   signal(SIGABRT, abort_handler);
   signal(SIGSEGV, abort_handler); /* bad pointers in partial snapshots: skip the segment */

   /* Mali-G2: arch major 15, 64-bit GPU ID form. */
   const uint64_t gpu_id = (15ull << 56) | 0xf0000000ull;

   unsigned nr_rings = 0;
   struct ring *rings = calloc(argc, sizeof(*rings));
   for (; a < argc; a++) {
      struct ring *r = &rings[nr_rings];
      if (sscanf(argv[a], "%llx:%x:%63s", &r->va, &r->size, r->label) < 2) {
         fprintf(stderr, "bad ring spec %s\n", argv[a]);
         continue;
      }
      nr_rings++;
   }

   bool first = true;
   for (char *save = NULL, *prefix = strtok_r(prefixes, ",", &save); prefix;
        prefix = strtok_r(NULL, ",", &save)) {
      printf("\n================ snapshot %s ================\n", prefix);
      struct pandecode_context *ctx = load_snapshot(dir, prefix, disasm, first);
      first = false;
      if (!ctx)
         continue;
      for (unsigned i = 0; i < nr_rings; i++) {
         struct ring *r = &rings[i];
         simple_mtx_lock(&ctx->lock);
         struct pandecode_mapped_memory *mem =
            pandecode_find_mapped_gpu_mem_containing(ctx, r->va);
         simple_mtx_unlock(&ctx->lock);
         if (!mem) {
            printf("\n######## ring %s 0x%llx: not in snapshot %s\n", r->label, r->va, prefix);
            continue;
         }
         unsigned size = r->size;
         uint64_t avail = mem->length - (r->va - mem->gpu_va);
         if (size > avail)
            size = avail;
         const uint64_t *instr =
            (const uint64_t *)((uint8_t *)mem->addr + (r->va - mem->gpu_va));
         int last = -1;
         for (unsigned k = 0; k < size / 8; k++)
            if (instr[k])
               last = k;
         unsigned end = last + 1;
         if (end < r->done) {
            printf("\n######## ring %s: last nonzero %u < already decoded %u (wrapped?); "
                   "restarting from 0\n", r->label, end, r->done);
            r->done = 0;
         }
         if (end == r->done) {
            printf("\n######## ring %s [%s]: no new instructions (%u total)\n", r->label, prefix,
                   end);
            continue;
         }
         printf("\n######## ring %s [%s] va=0x%llx instrs %u..%u (byte 0x%x..0x%x)\n", r->label,
                prefix, r->va, r->done, end - 1, r->done * 8, end * 8);
         if (sigsetjmp(interp_jmp, 1)) {
            in_interp = 0;
            in_disasm = 0;
            ctx->indent = 0;
            simple_mtx_unlock(&ctx->lock);
            printf("\n!!! pandecode assertion while decoding ring %s [%s]; rest of this segment "
                   "skipped (register state may be partial)\n", r->label, prefix);
         } else {
            in_interp = 1;
            pandecode_interpret_cs(ctx, r->va + r->done * 8, (end - r->done) * 8, gpu_id,
                                   r->regs);
            in_interp = 0;
         }
         r->done = end;
         printf("######## end ring %s [%s]; regs:\n", r->label, prefix);
         for (unsigned k = 0; k < 128; k += 8) {
            printf("  r%-3u", k);
            for (unsigned j = 0; j < 8; j++)
               printf(" %08x", r->regs[k + j]);
            printf("\n");
         }
      }
      /* Contexts keep pointers into injected buffers; leak them deliberately. */
   }
   return 0;
}
