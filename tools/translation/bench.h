/* Shared protocol for the offscreen D3D12 and Vulkan dispatch probes. */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

struct config {
   unsigned groups, dispatches, samples, warmup, independent, wide, record_only;
};

static void
adapter(const void *data, size_t bytes)
{
   const unsigned char *id = data;
   printf("adapter=");
   for (size_t i = 0; i < bytes; i++)
      printf("%02x", id[i]);
   printf("\n");
}

static uint64_t
now_ns(void)
{
#ifdef _WIN32
   LARGE_INTEGER t;
   static LARGE_INTEGER hz;
   if (!hz.QuadPart)
      QueryPerformanceFrequency(&hz);
   QueryPerformanceCounter(&t);
   return t.QuadPart / hz.QuadPart * 1000000000ull +
          t.QuadPart % hz.QuadPart * 1000000000ull / hz.QuadPart;
#else
   struct timespec t;
   clock_gettime(CLOCK_MONOTONIC, &t);
   return t.tv_sec * 1000000000ull + t.tv_nsec;
#endif
}

struct timing {
   uint64_t record, submit, wait, gpu;
};
static struct timing timings[256];
static uint64_t cpu_start, cpu_end;

/* Process time includes driver/translation workers in this process. A
 * separate server (Wine or a Vulkan bridge) isn't charged to this clock. */
static uint64_t
process_ns(void)
{
#ifdef _WIN32
   FILETIME created, exited, kernel, user;
   if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user))
      return 0;
   return ((((uint64_t)kernel.dwHighDateTime << 32) | kernel.dwLowDateTime) +
           (((uint64_t)user.dwHighDateTime << 32) | user.dwLowDateTime)) * 100;
#else
   struct timespec t;
   if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t))
      return 0;
   return t.tv_sec * 1000000000ull + t.tv_nsec;
#endif
}

static void
sample(const struct config *c, unsigned frame, uint64_t record_ns,
       uint64_t submit_ns, uint64_t wait_ns, uint64_t gpu_ns)
{
   if (frame + 1 == c->warmup)
      cpu_start = process_ns();
   if (frame + 1 == c->warmup + c->samples)
      cpu_end = process_ns();
   if (frame >= c->warmup)
      timings[frame - c->warmup] = (struct timing){record_ns, submit_ns, wait_ns, gpu_ns};
}

/* One batch maps word i to A * x + B * i + C modulo 2^32. Compose the
 * coefficients once so validation doesn't repeat the entire GPU workload. */
static int
verify(const struct config *c, const uint32_t *values)
{
   const unsigned width = c->groups * 64;
   const unsigned words = width * (c->independent ? c->dispatches : 1);
   uint32_t b = 0, constant = 0;
   for (unsigned f = 0; f < c->warmup + c->samples; f++) {
      for (unsigned d = 0; d < (c->independent ? 1 : c->dispatches); d++) {
         b = b * 1664525u + 1;
         constant = constant * 1664525u + 1013904223u + d;
      }
   }
   uint32_t hash = 2166136261u;
   for (unsigned i = 0; i < words; i++) {
      const uint32_t expected = b * (i + (c->independent ? i / width : 0)) + constant;
      if (values[i] != expected) {
         fprintf(stderr, "word %u got %08x expected %08x\n", i, values[i], expected);
         return 1;
      }
      hash = (hash ^ values[i]) * 16777619u;
   }
   printf("verified words=%u hash=%08x\n", words, hash);
   return 0;
}

static unsigned
arg(const char *str, unsigned max)
{
   char *end;
   unsigned long n = strtoul(str, &end, 10);
   if (!*str || strspn(str, "0123456789") != strlen(str) || *end || !n || n > max) {
      fprintf(stderr, "expected a number from 1 to %u, got %s\n", max, str);
      exit(2);
   }
   return (unsigned)n;
}

int run_bench(const struct config *c);

int
main(int argc, char **argv)
{
   if ((argc != 5 && (argc != 6 || strcmp(argv[5], "--record-only"))) ||
       (strcmp(argv[1], "chain") && strcmp(argv[1], "split")
#ifndef BENCH_D3D12
                     && strcmp(argv[1], "chain-uav")
#endif
                     )) {
      fprintf(stderr, "usage: %s chain|split groups dispatches samples [--record-only]\n", argv[0]);
      return 2;
   }
   struct config c = {arg(argv[2], 65535), arg(argv[3], 4096),
                      arg(argv[4], 256), 3, !strcmp(argv[1], "split"),
                      !strcmp(argv[1], "chain-uav"), argc == 6};
   if ((uint64_t)c.groups * c.dispatches > 262144) {
      fprintf(stderr, "groups * dispatches exceeds 262144\n");
      return 2;
   }
#ifdef BENCH_D3D12
   const char *api = "d3d12";
#else
   const char *api = c.wide ? "vulkan-uav" : "vulkan";
#endif
#ifdef _WIN32
   const char *abi = GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version")
                        ? "wine" : "windows";
#elif defined(__aarch64__)
   const char *abi = "linux-arm64";
#else
   const char *abi = "linux-host";
#endif
   printf("%s api=%s abi=%s mode=%s groups=%u dispatches=%u samples=%u warmup=%u\n",
          c.record_only ? "record-only" : "bench", api, abi, c.independent ? "split" : "chain",
          c.groups, c.dispatches, c.samples, c.warmup);
   int status = run_bench(&c);
   if (status)
      return status;
   if (c.record_only) {
      printf("recorded batches=%u dispatches=%u\n", c.warmup + c.samples,
             (c.warmup + c.samples) * c.dispatches);
      return 0;
   }
   printf("process_ns=%" PRIu64 "\n", cpu_start && cpu_end > cpu_start ? cpu_end - cpu_start : 0);
   for (unsigned i = 0; i < c.samples; i++) {
      const struct timing *t = &timings[i];
      printf("ns %u %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64 "\n",
             i, t->record, t->submit, t->wait, t->gpu);
   }
   return 0;
}
