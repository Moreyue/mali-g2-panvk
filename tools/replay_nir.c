#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#ifdef __ANDROID__
#include <dlfcn.h>
#include <unwind.h>
#else
#include <execinfo.h>
#endif
#include <signal.h>
#include <stdint.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <ucontext.h>
#include <unistd.h>
#include "compiler/glsl_types.h"
#include "compiler/nir/nir.h"
#include "compiler/nir/nir_builder.h"
#include "compiler/nir/nir_serialize.h"
#include "panfrost/compiler/pan_compiler.h"
#include "panfrost/model/pan_model.h"
#include "util/u_dynarray.h"


/* MALI_G2_REPLAY_MEDIUMP: compute every 32-bit float ALU op (arithmetic, transcendental,
 * comparison) in 16 bits, as spirv_to_nir's mediump_16bit_alu does for RelaxedPrecision
 * results: sources through f2f16, results back through f2f32. Derivatives are intrinsics
 * here and stay 32-bit (mediump_16bit_derivatives is off). Only for finding 16-bit code the backend can't
 * compile or the v15 encoder can't encode. */
static bool
replay_mediump_op(nir_op op)
{
    const nir_op_info *info = &nir_op_infos[op];

    switch (op) {
    case nir_op_fquantize2f16:
        return false;
    default:
        break;
    }
    if (info->output_type != nir_type_float && info->output_type != nir_type_bool)
        return false;
    bool any_float = false;
    for (unsigned i = 0; i < info->num_inputs; i++) {
        if (info->input_types[i] == nir_type_float)
            any_float = true;
        else if (nir_alu_type_get_base_type(info->input_types[i]) != nir_type_bool)
            return false;
    }
    return any_float;
}

static void
replay_mediump(nir_shader *nir)
{
    nir_foreach_function_impl(impl, nir) {
        nir_builder b = nir_builder_create(impl);
        nir_foreach_block(block, impl) {
            nir_foreach_instr_safe(instr, block) {
                if (instr->type != nir_instr_type_alu)
                    continue;
                nir_alu_instr *alu = nir_instr_as_alu(instr);
                const nir_op_info *info = &nir_op_infos[alu->op];
                if (!replay_mediump_op(alu->op))
                    continue;
                bool ok = true;
                for (unsigned i = 0; i < info->num_inputs; i++) {
                    if (info->input_types[i] == nir_type_float &&
                        alu->src[i].src.ssa->bit_size != 32)
                        ok = false;
                }
                if (!ok || (info->output_type == nir_type_float && alu->def.bit_size != 32))
                    continue;
                b.cursor = nir_before_instr(instr);
                for (unsigned i = 0; i < info->num_inputs; i++) {
                    if (info->input_types[i] != nir_type_float)
                        continue;
                    nir_def *h = nir_f2f16(&b, alu->src[i].src.ssa);
                    nir_src_rewrite(&alu->src[i].src, h);
                }
                if (info->output_type == nir_type_float) {
                    alu->def.bit_size = 16;
                    b.cursor = nir_after_instr(instr);
                    nir_def *f = nir_f2f32(&b, &alu->def);
                    nir_def_rewrite_uses_after(&alu->def, f);
                }
            }
        }
        nir_progress(true, impl, nir_metadata_control_flow);
    }
}

#ifdef __ANDROID__
static _Unwind_Reason_Code print_frame(struct _Unwind_Context *frame, void *data)
{
    unsigned *count = data;
    uintptr_t pc = _Unwind_GetIP(frame);
    Dl_info info;
    if (dladdr((void *)pc, &info))
        dprintf(STDERR_FILENO, "frame=%u pc=%#lx object=%s offset=%#lx\n", *count,
                (unsigned long)pc, info.dli_fname,
                (unsigned long)(pc - (uintptr_t)info.dli_fbase));
    else
        dprintf(STDERR_FILENO, "frame=%u pc=%#lx\n", *count, (unsigned long)pc);
    return ++*count >= 64 ? _URC_END_OF_STACK : _URC_NO_REASON;
}
#endif

static void crash(int signal, siginfo_t *info, void *context)
{
    (void)context;
    dprintf(STDERR_FILENO, "REPLAY_CRASH signal=%d address=%p\n", signal, info->si_addr);
#if defined(__aarch64__)
    ucontext_t *state = context;
    dprintf(STDERR_FILENO, "pc=%#lx lr=%#lx\n", (unsigned long)state->uc_mcontext.pc,
            (unsigned long)state->uc_mcontext.regs[30]);
#endif
#ifdef __ANDROID__
    unsigned count = 0;
    _Unwind_Backtrace(print_frame, &count);
#else
    void *frames[64];
    int count = backtrace(frames, 64);
    backtrace_symbols_fd(frames, count, STDERR_FILENO);
#endif
    _exit(128 + signal);
}

static int replay_one(const char *path, const char *output_path)
{
    FILE *file = fopen(path, "rb");
    if (!file || fseek(file, 0, SEEK_END))
        return 1;
    long size = ftell(file);
    if (size < 28 || size > 2097152 || fseek(file, 0, SEEK_SET))
        return 1;
    void *data = malloc(size);
    if (!data || fread(data, 1, size, file) != (size_t)size)
        return 1;
    fclose(file);
    struct blob_reader reader;
    blob_reader_init(&reader, data, size);
    const void *magic = blob_read_bytes(&reader, 8);
    if (!magic || memcmp(magic, "G2NIR001", 8))
        return 1;
    uint32_t stage = blob_read_uint32(&reader);
    uint32_t point = blob_read_uint32(&reader);
    uint32_t inputs_size = blob_read_uint32(&reader);
    uint32_t info_size = blob_read_uint32(&reader);
    uint32_t layout_size = blob_read_uint32(&reader);
    struct pan_compile_inputs inputs;
    struct pan_shader_info info;
    struct pan_varying_layout layout;
    /* Older dumps differ in two places: made while PAN_MAX_PUSH was 128 they have a smaller
     * pan_fau_layout inside the info (128 words and a 128-bit bitset), and made before
     * exp204 they lack writes_buffers (the bool and the padding up to sampler_count). */
    const size_t old_words = 128 * sizeof(union pan_fau_entry), old_bits = 128 / 8;
    const size_t grow = sizeof(info.fau.words) - old_words + sizeof(info.fau.is_const) - old_bits;
    const size_t wb_off = offsetof(struct pan_shader_info, writes_buffers);
    const size_t wb_gap = offsetof(struct pan_shader_info, sampler_count) - wb_off;
    const size_t fau_off = offsetof(struct pan_shader_info, fau);
    /* The info is 8-byte aligned, so a removed field can also take tail padding with it. */
    const size_t align = _Alignof(struct pan_shader_info);
    bool old_fau = false, no_wb = false, found = false;
    for (int c = 0; c < 4 && !found; c++) {
        size_t n = info_size + ((c & 1) ? grow : 0) + ((c & 2) ? wb_gap : 0);
        if ((n + align - 1) / align * align == sizeof(info)) {
            old_fau = c & 1;
            no_wb = c & 2;
            found = true;
        }
    }
    if (!found) {
        fprintf(stderr, "replay_nir: info size %u, expected %zu (fau +%zu, writes_buffers +%zu)\n",
                info_size, sizeof(info), grow, wb_gap);
        return 1;
    }
    if (inputs_size != sizeof(inputs) ||
        (layout_size && layout_size != sizeof(layout)) || stage >= MESA_SHADER_STAGES)
        return 1;
    blob_copy_bytes(&reader, &inputs, sizeof(inputs));
    {
        /* Rebuild the current layout field range by field range. Ranges in the new layout:
         * [0, a) [a, b) ... with the inserted pieces zeroed. */
        uint8_t raw[sizeof(info)], *dst = (uint8_t *)&info;
        const size_t rest = offsetof(struct pan_fau_layout, is_const) + sizeof(info.fau.is_const);
        size_t r = 0, w = 0;
        memset(&info, 0, sizeof(info));
        blob_copy_bytes(&reader, raw, info_size);
        /* walk the two change points in ascending order of their new offset */
        size_t pts[2] = {fau_off, wb_off};
        if (pts[0] > pts[1]) { size_t t = pts[0]; pts[0] = pts[1]; pts[1] = t; }
        for (int k = 0; k < 2; k++) {
            memcpy(dst + w, raw + r, pts[k] - w);
            r += pts[k] - w;
            w = pts[k];
            if (pts[k] == fau_off) {
                if (old_fau) {
                    memcpy(info.fau.words, raw + r, old_words);
                    r += old_words;
                    memcpy(info.fau.is_const, raw + r, old_bits);
                    r += old_bits;
                    const size_t tail = sizeof(info.fau) - rest;
                    memcpy(dst + w + rest, raw + r, tail);
                    r += tail;
                } else {
                    memcpy(dst + w, raw + r, sizeof(info.fau));
                    r += sizeof(info.fau);
                }
                w += sizeof(info.fau);
            } else if (no_wb) {
                w += wb_gap;
            }
        }
        memcpy(dst + w, raw + r, MIN2(sizeof(info) - w, info_size - r));
    }
    if (layout_size)
        blob_copy_bytes(&reader, &layout, sizeof(layout));
    if (reader.overrun || inputs.arch != 15 || inputs.model || inputs.varying_layout)
        return 1;
    inputs.model = pan_get_model(UINT64_C(0x0f080600f0000103), 0, 16, 0);
    inputs.varying_layout = layout_size ? &layout : NULL;
    glsl_type_singleton_init_or_ref();
    const nir_shader_compiler_options *options =
        pan_get_nir_shader_compiler_options(inputs.arch, stage, inputs.is_blend);
    nir_shader *nir = nir_deserialize(NULL, options, &reader);
    if (!nir || reader.overrun || reader.current != reader.end)
        return 1;
    if (getenv("MALI_G2_REPLAY_FASTMATH")) {
        nir_foreach_function_impl(impl, nir) {
            nir_foreach_block(block, impl) {
                nir_foreach_instr(instr, block) {
                    if (instr->type == nir_instr_type_alu)
                        nir_instr_as_alu(instr)->fp_math_ctrl = nir_fp_fast_math;
                }
            }
        }
    }
    if (getenv("MALI_G2_REPLAY_MEDIUMP"))
        replay_mediump(nir);
    if (getenv("MALI_G2_REPLAY_PRINT_NIR"))
        nir_print_shader(nir, stderr);
    if (!point) {
        printf("PIPELINE_NIR_READ_PASS stage=%u\n", stage);
        ralloc_free(nir);
        glsl_type_singleton_decref();
        free(data);
        return 0;
    }
    /* PAN_G2_PILOT: the dumps hold the NIR as panvk hands it to the compiler without the
     * switch; apply the same pass here (panvk leaves 8 of the 64 FAU slots alone). */
    if (stage == MESA_SHADER_FRAGMENT && (pan_g2_pilot() & 1) && inputs.fau.reserved < 112) {
        struct pan_g2_pilot pilot;
        unsigned stats[8] = {0};
        const unsigned words = pan_nir_g2_pilot(nir, inputs.fau.reserved,
                                                112 - inputs.fau.reserved, &pilot, stats);
        fprintf(stderr, "PILOT nodes=%u cand=%u roots=%u check=%u words=%u leaves=%u ops=%u base=%u "
                        "condcand=%u condkept=%u ranked=%u gone=%u\n",
                stats[0], stats[1], stats[2], stats[3], words, pilot.leaf_count, pilot.op_count,
                inputs.fau.reserved, stats[4], stats[5], stats[6], stats[7]);
        static const char *const names[] = {"movi", "and", "or", "xor", "add", "sub", "umin",
                                            "not", "shl", "shr", "store", "flush"};
        unsigned hist[12] = {0};
        for (unsigned i = 0; i < pilot.op_count; i++)
            hist[pilot.ops[i].op < 12 ? pilot.ops[i].op : 11]++;
        fprintf(stderr, "PILOT_OPS");
        for (unsigned i = 0; i < 12; i++)
            fprintf(stderr, " %s=%u", names[i], hist[i]);
        fprintf(stderr, "\n");
        inputs.fau.reserved = (inputs.fau.reserved + words + 1) & ~1u;
        if (getenv("MALI_G2_REPLAY_PRINT_NIR"))
            nir_print_shader(nir, stderr);
    }
    if (stage == MESA_SHADER_FRAGMENT && getenv("MALI_G2_REPLAY_GUARD")) {
        struct pan_g2_discard_guard g;
        pan_nir_g2_discard_guard(nir, &g);
        fprintf(stderr, "GUARD uses_discard=%u discards=%u valid=%u word=%u mask=0x%x\n",
                nir->info.fs.uses_discard, g.discards, g.valid, g.word, g.mask);
    }
    /* PAN_G2_TEX_SIZE_FAU: same pass as panvk's g2_tex_size_hoist(), after the pilot. */
    if (stage == MESA_SHADER_FRAGMENT && pan_g2_tex_size_fau() && inputs.fau.reserved < 112) {
        struct pan_g2_texsz texsz;
        const unsigned words = pan_nir_g2_tex_size(nir, pan_g2_tex_size_fau(),
                                                   inputs.fau.reserved, 112 - inputs.fau.reserved,
                                                   NULL, NULL, &texsz);
        fprintf(stderr, "TEXSZ words=%u base=%u", words, inputs.fau.reserved);
        for (unsigned i = 0; i < texsz.count; i++)
            fprintf(stderr, " [w%u t%u o%u f%u k%u s%g]", texsz.w[i].word, texsz.w[i].table,
                    texsz.w[i].offset, texsz.w[i].field, texsz.w[i].kind, texsz.w[i].scale);
        fprintf(stderr, "\n");
        inputs.fau.reserved = (inputs.fau.reserved + words + 1) & ~1u;
    }
    fprintf(stderr, "REPLAY_BEGIN file=%s stage=%u fau_reserved=%u\n", path, stage,
            inputs.fau.reserved);
    struct util_dynarray binary = UTIL_DYNARRAY_INIT;
    pan_shader_compile(nir, &inputs, &binary, &info);
    printf("REPLAY_PASS stage=%u regs=%u tls=%u fau=%u bytes=%u preload=0x%llx\n", stage,
           info.work_reg_count, info.tls_size, info.fau.count, binary.size,
           (unsigned long long)info.preload);
    if (output_path) {
        FILE *output = fopen(output_path, "wb");
        if (!output || fwrite(binary.data, 1, binary.size, output) != binary.size ||
            fclose(output))
            return 1;
    }
    util_dynarray_fini(&binary);
    ralloc_free(nir);
    glsl_type_singleton_decref();
    free(data);
    return 0;
}

struct batch {
    char **paths;
    size_t count, next, passed;
    int failure;
    pthread_mutex_t mutex;
};

static void *run_batch(void *data)
{
    struct batch *batch = data;
    void *alternate = malloc(65536);
    if (alternate) {
        stack_t stack = {.ss_sp = alternate, .ss_size = 65536};
        sigaltstack(&stack, NULL);
    }
    for (;;) {
        pthread_mutex_lock(&batch->mutex);
        size_t index = batch->next++;
        int failed = batch->failure;
        pthread_mutex_unlock(&batch->mutex);
        if (failed || index >= batch->count)
            break;
        int result = replay_one(batch->paths[index], NULL);
        pthread_mutex_lock(&batch->mutex);
        if (result)
            batch->failure = result;
        else
            batch->passed++;
        pthread_mutex_unlock(&batch->mutex);
    }
    if (alternate) {
        stack_t stack = {.ss_flags = SS_DISABLE};
        sigaltstack(&stack, NULL);
        free(alternate);
    }
    return NULL;
}

/* MALI_G2_REPLAY_PROF=<file>: sample the call stack every millisecond of CPU time (SIGPROF) while one
 * shader compiles and write one line per sample: the return addresses as offsets into the module that holds
 * them (module path, then hex offsets, innermost first). Symbolize with tools/ctprof.py (addr2line). */
#ifndef __ANDROID__
#include <dlfcn.h>
#define PROF_DEPTH 48
#define PROF_MAX 400000
static void **prof_buf;
static unsigned prof_count;

static void prof_tick(int signal)
{
    (void)signal;
    if (prof_count >= PROF_MAX)
        return;
    void **slot = prof_buf + (size_t)prof_count * PROF_DEPTH;
    int n = backtrace(slot, PROF_DEPTH);
    if (n < PROF_DEPTH)
        slot[n] = NULL;
    prof_count++;
}

static void prof_start(void)
{
    prof_buf = calloc((size_t)PROF_MAX * PROF_DEPTH, sizeof(void *));
    if (!prof_buf)
        return;
    void *warm[4];
    backtrace(warm, 4); /* loads libgcc outside the signal handler */
    signal(SIGPROF, prof_tick);
    struct itimerval timer = {.it_interval = {0, 1000}, .it_value = {0, 1000}};
    setitimer(ITIMER_PROF, &timer, NULL);
}

static void prof_stop(const char *path)
{
    struct itimerval off = {0};
    setitimer(ITIMER_PROF, &off, NULL);
    FILE *out = prof_buf ? fopen(path, "w") : NULL;
    if (!out)
        return;
    for (unsigned i = 0; i < prof_count; i++) {
        void **slot = prof_buf + (size_t)i * PROF_DEPTH;
        /* frame 0 is prof_tick, frame 1 the signal trampoline */
        for (unsigned f = 2; f < PROF_DEPTH && slot[f]; f++) {
            Dl_info info;
            if (dladdr(slot[f], &info) && info.dli_fname)
                fprintf(out, "%s%s+%lx", f > 2 ? " " : "", info.dli_fname,
                        (unsigned long)((char *)slot[f] - (char *)info.dli_fbase - 1));
        }
        fprintf(out, "\n");
    }
    fclose(out);
    fprintf(stderr, "PROF samples=%u\n", prof_count);
}
#else
static void prof_start(void) {}
static void prof_stop(const char *path) { (void)path; }
#endif

int main(int argc, char **argv)
{
    if (argc < 2 || argc > 3)
        return 2;
    struct sigaction action = {.sa_sigaction = crash, .sa_flags = SA_SIGINFO | SA_ONSTACK};
    sigemptyset(&action.sa_mask);
    sigaction(SIGSEGV, &action, NULL);
    sigaction(SIGABRT, &action, NULL);
    sigaction(SIGBUS, &action, NULL);
    sigaction(SIGILL, &action, NULL);
    if (strcmp(argv[1], "--batch")) {
        const char *prof = getenv("MALI_G2_REPLAY_PROF");
        if (prof)
            prof_start();
        int result = replay_one(argv[1], argc == 3 ? argv[2] : NULL);
        if (prof)
            prof_stop(prof);
        return result;
    }
    if (argc != 3)
        return 2;
    FILE *list = fopen(argv[2], "r");
    if (!list)
        return 1;
    struct batch batch = {.mutex = PTHREAD_MUTEX_INITIALIZER};
    char *line = NULL;
    size_t capacity = 0;
    while (getline(&line, &capacity, list) >= 0) {
        line[strcspn(line, "\r\n")] = 0;
        if (!line[0])
            continue;
        char **paths = realloc(batch.paths, (batch.count + 1) * sizeof(*paths));
        if (!paths)
            return 1;
        batch.paths = paths;
        batch.paths[batch.count++] = strdup(line);
        if (!batch.paths[batch.count - 1])
            return 1;
    }
    free(line);
    fclose(list);
    unsigned threads = getenv("MALI_G2_REPLAY_THREADS") ?
        strtoul(getenv("MALI_G2_REPLAY_THREADS"), NULL, 10) : 2;
    if (!threads || threads > 16)
        return 2;
    pthread_t workers[16];
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    if (getenv("MALI_G2_REPLAY_STACK_KB") &&
        pthread_attr_setstacksize(&attributes,
            strtoul(getenv("MALI_G2_REPLAY_STACK_KB"), NULL, 10) * 1024))
        return 2;
    glsl_type_singleton_init_or_ref();
    for (unsigned i = 0; i < threads; i++)
        if (pthread_create(&workers[i], &attributes, run_batch, &batch))
            return 1;
    for (unsigned i = 0; i < threads; i++)
        pthread_join(workers[i], NULL);
    pthread_attr_destroy(&attributes);
    printf("REPLAY_BATCH_%s passed=%zu/%zu threads=%u\n",
           batch.failure ? "FAIL" : "PASS", batch.passed, batch.count, threads);
    for (size_t i = 0; i < batch.count; i++)
        free(batch.paths[i]);
    free(batch.paths);
    glsl_type_singleton_decref();
    return batch.failure;
}
