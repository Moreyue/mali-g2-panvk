/*
 * Copyright 2026 mali-g2-project
 * SPDX-License-Identifier: MIT
 */

#include "panvk_g2_rec.h"
#include "panvk_device.h"
#include "panvk_image.h"
#include "panvk_physical_device.h"

#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <time.h>

#include "c11/threads.h"
#include "util/log.h"
#include "util/os_time.h"
#include "util/simple_mtx.h"
#include "util/u_atomic.h"
#include "util/u_debug.h"
#include "util/u_thread.h"
#include "util/macros.h"

#include "vk_cmd_enqueue_entrypoints.h"
#include "vk_command_buffer.h"
#include "vk_common_entrypoints.h"
#include "vk_queue.h"

DEBUG_GET_ONCE_NUM_OPTION(g2_record_thread, "PANVK_G2_RECORD_THREAD", 8)

/* Commands handed to the worker at a time: few enough for it to start early, enough for the hand
 * over not to count. */
#define REC_CHUNK 192
#define REC_JOBS  1024 /* a power of two */

enum {
   REC_SAME_THREAD = 1,
   REC_WORKER = 2,
   REC_STATS = 4,
   REC_AUTO = 8,
   /* With REC_AUTO, to find out what it costs while it does nothing: the application calls the driver's vkCmd* functions
    * themselves, and nothing ever goes to the worker. */
   REC_NO_FORWARD = 16,
};

/* REC_AUTO: whether a thread's command buffers go to the worker, from how much of a core the two of them use. A thread that is
 * almost always running is what the frame waits for, and then the worker takes part of it over; a pair that would do with one
 * thread again goes back to one, since handing over is work too. Only one thread at a time: the worker is one thread, and an
 * application that records on several is faster without it. */
#define REC_AUTO_WINDOW_NS   500000000ll
#if DETECT_OS_ANDROID
#define REC_AUTO_BUSY        75
#define REC_AUTO_CALM        60
#else
/* PC games hand work to a pool of threads and wait for it: the thread that records sleeps half of the frame and is
 * still what the frame waits for. */
#define REC_AUTO_BUSY        45
#define REC_AUTO_CALM        30
#endif
#define REC_AUTO_BUSY_TIMES  3
#define REC_AUTO_CALM_TIMES  6
/* The worker's part of a core below which it is of no use, and how long to leave it then. */
#define REC_AUTO_USELESS     8
#define REC_AUTO_PAUSE_NS    30000000000ll

struct rec_job {
   struct vk_command_buffer *cmd;
   /* Execute up to and including this one, NULL for nothing. */
   struct vk_cmd_queue_entry *last;
   bool end;
};

/* Calls that may take away what commands not executed yet refer to. */
enum rec_call {
   REC_CALL_BEGIN,
   REC_CALL_RESET,
   REC_CALL_DESTROY,
   REC_CALL_FREE_SETS,
   REC_CALL_UPDATE,
   REC_CALL_COUNT,
};

struct panvk_g2_rec {
   unsigned mode;
   /* The device's table before the functions here went into it. */
   struct vk_device_dispatch_table real;

   thrd_t thread;
   bool running;
   mtx_t lock;
   cnd_t work, done;
   bool worker_sleeps, stop;
   unsigned waiters;
   struct rec_job jobs[REC_JOBS];
   /* Jobs taken and added so far, under the lock. outstanding is read without it. */
   uint32_t tail, head;
   uint32_t outstanding;

   /* REC_AUTO: the thread whose command buffers go to the worker (the address of its rec_auto_state), 0 for none, and when it
    * last looked at its load. A thread may end, or stop recording, without a word: another one can take its place then. */
   uintptr_t owner;
   int64_t owner_seen_ns;

   struct {
      uint64_t commands, jobs, submits, execute_ns, submit_wait_ns, call_wait_ns;
      uint64_t calls[REC_CALL_COUNT], calls_waited[REC_CALL_COUNT];
      int64_t since_ns;
   } stats;
};

bool
panvk_g2_rec_enabled(const struct panvk_device *dev)
{
   return dev->g2_rec != NULL;
}

static struct panvk_g2_rec *
rec_of(VkDevice device)
{
   VK_FROM_HANDLE(panvk_device, dev, device);
   return dev->g2_rec;
}

static void
rec_execute(struct panvk_g2_rec *rec, const struct rec_job *job)
{
   struct vk_command_buffer *cmd = job->cmd;
   const VkCommandBuffer handle = vk_command_buffer_to_handle(cmd);

   if (job->last) {
      vk_cmd_queue_execute_range(&cmd->cmd_queue, cmd->deferred.executed, job->last, handle,
                                 &rec->real);
      cmd->deferred.executed = job->last;
   }
   if (job->end)
      rec->real.EndCommandBuffer(handle);
}

static int
rec_thread(void *data)
{
   struct panvk_g2_rec *rec = data;

   u_thread_setname("panvk-record");
   mtx_lock(&rec->lock);
   while (true) {
      while (rec->tail == rec->head && !rec->stop) {
         rec->worker_sleeps = true;
         cnd_wait(&rec->work, &rec->lock);
         rec->worker_sleeps = false;
      }
      if (rec->tail == rec->head)
         break;
      const struct rec_job job = rec->jobs[rec->tail % REC_JOBS];
      mtx_unlock(&rec->lock);

      const int64_t t0 = rec->mode & REC_STATS ? os_time_get_nano() : 0;
      rec_execute(rec, &job);
      if (rec->mode & REC_STATS)
         rec->stats.execute_ns += os_time_get_nano() - t0;

      mtx_lock(&rec->lock);
      rec->tail++;
      job.cmd->deferred.pending--;
      p_atomic_set(&rec->outstanding, rec->head - rec->tail);
      if (rec->waiters)
         cnd_broadcast(&rec->done);
   }
   mtx_unlock(&rec->lock);
   return 0;
}

static void
rec_push(struct panvk_g2_rec *rec, struct vk_command_buffer *cmd, bool end)
{
   struct vk_cmd_queue *queue = &cmd->cmd_queue;
   struct rec_job job = {.cmd = cmd, .end = end};

   /* Nothing new is added once the command buffer has an error. */
   if (!list_is_empty(&queue->cmds))
      job.last = list_last_entry(&queue->cmds, struct vk_cmd_queue_entry, cmd_link);
   if (job.last == cmd->deferred.handed)
      job.last = NULL;
   else
      cmd->deferred.handed = job.last;
   rec->stats.commands += cmd->deferred.count;
   rec->stats.jobs++;
   cmd->deferred.count = 0;
   if (!job.last && !end)
      return;

   mtx_lock(&rec->lock);
   while (rec->head - rec->tail == REC_JOBS) {
      rec->waiters++;
      cnd_wait(&rec->done, &rec->lock);
      rec->waiters--;
   }
   rec->jobs[rec->head++ % REC_JOBS] = job;
   cmd->deferred.pending++;
   p_atomic_set(&rec->outstanding, rec->head - rec->tail);
   const bool wake = rec->worker_sleeps;
   mtx_unlock(&rec->lock);
   if (wake)
      cnd_signal(&rec->work);
}

static void
rec_full(struct vk_command_buffer *cmd)
{
   rec_push(container_of(cmd->base.device, struct panvk_device, vk)->g2_rec, cmd, false);
}

/* Waits until the worker has done all it has been given, or all of one command buffer. */
static void
rec_wait(struct panvk_g2_rec *rec, const struct vk_command_buffer *cmd, uint64_t *waited_ns)
{
   if (!p_atomic_read(&rec->outstanding))
      return;
   const int64_t t0 = os_time_get_nano();
   mtx_lock(&rec->lock);
   const uint32_t until = rec->head;
   while (cmd ? cmd->deferred.pending : (int32_t)(until - rec->tail) > 0) {
      rec->waiters++;
      cnd_wait(&rec->done, &rec->lock);
      rec->waiters--;
   }
   mtx_unlock(&rec->lock);
   *waited_ns += os_time_get_nano() - t0;
}

static void
rec_before(struct panvk_g2_rec *rec, const struct vk_command_buffer *cmd, enum rec_call call)
{
   rec->stats.calls[call]++;
   if (!p_atomic_read(&rec->outstanding))
      return;
   /* The worker itself frees things of its own while it executes. */
   if (rec->running && thrd_equal(thrd_current(), rec->thread))
      return;
   rec->stats.calls_waited[call]++;
   rec_wait(rec, cmd, &rec->stats.call_wait_ns);
}

/* Before a command buffer is reset. What its command pool shares between command buffers has locks
 * of its own, so a primary one only waits for itself. A secondary one may still be read for a
 * primary one that executes it. */
static void
rec_before_cmd(struct panvk_g2_rec *rec, const struct vk_command_buffer *cmd, enum rec_call call)
{
   rec_before(rec, cmd->level == VK_COMMAND_BUFFER_LEVEL_PRIMARY ? cmd : NULL, call);
}

static void
rec_report(struct panvk_g2_rec *rec)
{
   if (++rec->stats.submits < 1000)
      return;
   const int64_t now = os_time_get_nano();
   const double n = rec->stats.submits;
   mesa_logi("panvk record: %.1f s, per submission %.0f commands in %.1f jobs, executing %.1f us, "
             "submission waited %.1f us, other calls %.1f us; calls (and waits) a submission: "
             "begin %.1f (%.1f), reset %.1f (%.1f), destroy %.1f (%.1f), free sets %.1f (%.1f), "
             "update sets %.1f", rec->stats.since_ns ? (now - rec->stats.since_ns) / 1e9 : 0.0,
             rec->stats.commands / n, rec->stats.jobs / n, rec->stats.execute_ns / 1e3 / n,
             rec->stats.submit_wait_ns / 1e3 / n, rec->stats.call_wait_ns / 1e3 / n,
             rec->stats.calls[REC_CALL_BEGIN] / n, rec->stats.calls_waited[REC_CALL_BEGIN] / n,
             rec->stats.calls[REC_CALL_RESET] / n, rec->stats.calls_waited[REC_CALL_RESET] / n,
             rec->stats.calls[REC_CALL_DESTROY] / n, rec->stats.calls_waited[REC_CALL_DESTROY] / n,
             rec->stats.calls[REC_CALL_FREE_SETS] / n,
             rec->stats.calls_waited[REC_CALL_FREE_SETS] / n, rec->stats.calls[REC_CALL_UPDATE] / n);
   memset(&rec->stats, 0, sizeof(rec->stats));
   rec->stats.since_ns = now;
}

/* The vkCmd* functions the application has with REC_AUTO only jump to what is in vk_cmd_forward_table: the driver's own, and
 * from the first time a thread's commands go to the worker the ones that can queue them. It stays like that: a command buffer
 * begun before a thread went back may still be recorded. One table for the process, so only for devices with the same
 * functions, which all of one GPU have. */
static simple_mtx_t rec_forward_lock = SIMPLE_MTX_INITIALIZER;
static struct vk_device_dispatch_table rec_forward_real;
static bool rec_forward_set, rec_forward_queues;

/* A dispatch table as an array. */
typedef PFN_vkVoidFunction __attribute__((may_alias)) rec_entry;
#define REC_ENTRIES (sizeof(struct vk_device_dispatch_table) / sizeof(rec_entry))
static_assert(sizeof(struct vk_device_dispatch_table) % sizeof(rec_entry) == 0, "only function pointers");

/* Puts the functions of a set into a table, where the driver has the command. */
static void
rec_use(struct vk_device_dispatch_table *table, const struct vk_device_dispatch_table *real,
        const struct vk_device_entrypoint_table *set)
{
   /* Only the vkCmd* functions that can be queued: filling a table clears the rest of it. */
   struct vk_device_dispatch_table with;
   vk_device_dispatch_table_from_entrypoints(&with, set, true);
   rec_entry *to = (rec_entry *)table;
   const rec_entry *from = (const rec_entry *)&with, *have = (const rec_entry *)real;
   for (size_t i = 0; i < REC_ENTRIES; i++)
      if (from[i] && have[i])
         __atomic_store_n(&to[i], from[i], __ATOMIC_RELEASE);
}

static bool
rec_forward_init(const struct vk_device_dispatch_table *real)
{
   simple_mtx_lock(&rec_forward_lock);
   if (!rec_forward_set) {
      rec_forward_real = *real;
      vk_cmd_forward_table = *real;
      rec_forward_set = true;
   }
   const bool same = !memcmp(&rec_forward_real, real, sizeof(*real));
   simple_mtx_unlock(&rec_forward_lock);
   return same;
}

static void
rec_forward_to_queue(void)
{
   simple_mtx_lock(&rec_forward_lock);
   if (rec_forward_set && !rec_forward_queues) {
      rec_use(&vk_cmd_forward_table, &rec_forward_real, &vk_cmd_enqueue_if_deferred_device_entrypoints);
      rec_forward_queues = true;
   }
   simple_mtx_unlock(&rec_forward_lock);
}

static int64_t
rec_cpu_ns(clockid_t clock)
{
   struct timespec ts;
   return clock_gettime(clock, &ts) ? 0 : ts.tv_sec * 1000000000ll + ts.tv_nsec;
}

static __thread struct rec_auto {
   const struct panvk_g2_rec *rec;
   int64_t since_ns, cpu_ns, worker_ns, pause_end_ns;
   unsigned busy, calm;
} rec_auto_state;

/* Whether the command buffer this thread begins now is recorded on the worker. */
static bool
rec_auto(struct panvk_g2_rec *rec)
{
   struct rec_auto *a = &rec_auto_state;
   if (a->rec != rec)
      *a = (struct rec_auto){.rec = rec};
   const int64_t now = os_time_get_nano();
   uintptr_t owner = __atomic_load_n(&rec->owner, __ATOMIC_ACQUIRE);
   const bool mine = owner == (uintptr_t)a;
   if (a->since_ns && now - a->since_ns < REC_AUTO_WINDOW_NS)
      return mine;

   clockid_t clock;
   const int64_t cpu = rec_cpu_ns(CLOCK_THREAD_CPUTIME_ID);
   const int64_t worker = pthread_getcpuclockid(rec->thread, &clock) ? 0 : rec_cpu_ns(clock);
   const int64_t time = now - a->since_ns;
   /* Nothing to compare with yet, or a thread that only records now and then. */
   const bool known = a->since_ns && time < 4 * REC_AUTO_WINDOW_NS;
   const int64_t share = known ? (cpu - a->cpu_ns) * 100 / time : 0;
   const int64_t worker_share = known ? (worker - a->worker_ns) * 100 / time : 0;
   a->since_ns = now;
   a->cpu_ns = cpu;
   a->worker_ns = worker;

   if (!mine) {
      a->busy = share >= REC_AUTO_BUSY ? a->busy + 1 : 0;
      if (a->busy < REC_AUTO_BUSY_TIMES || now < a->pause_end_ns)
         return false;
      a->busy = a->calm = 0;
      if (owner && now - p_atomic_read(&rec->owner_seen_ns) < 4 * REC_AUTO_WINDOW_NS)
         return false;
      if (!__atomic_compare_exchange_n(&rec->owner, &owner, (uintptr_t)a, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
         return false;
      p_atomic_set(&rec->owner_seen_ns, now);
      rec_forward_to_queue();
      mesa_logi("panvk record: a thread that records is busy %d%% of the time, the driver's thread takes part of it",
                (int)share);
      return true;
   }

   p_atomic_set(&rec->owner_seen_ns, now);
   const bool useless = known && worker_share < REC_AUTO_USELESS;
   a->calm = !known || useless || share + worker_share < REC_AUTO_CALM ? a->calm + 1 : 0;
   if (a->calm < REC_AUTO_CALM_TIMES)
      return true;
   mesa_logi("panvk record: back on one thread (%d%% and %d%% busy)", (int)share, (int)worker_share);
   if (useless)
      a->pause_end_ns = now + REC_AUTO_PAUSE_NS;
   a->busy = a->calm = 0;
   __atomic_compare_exchange_n(&rec->owner, &owner, 0, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
   /* This thread records by itself from here on: not next to what the worker still has to do for it. */
   rec_wait(rec, NULL, &rec->stats.call_wait_ns);
   return false;
}

static VKAPI_ATTR VkResult VKAPI_CALL
rec_BeginCommandBuffer(VkCommandBuffer commandBuffer, const VkCommandBufferBeginInfo *info)
{
   VK_FROM_HANDLE(vk_command_buffer, cmd, commandBuffer);
   struct panvk_g2_rec *rec = container_of(cmd->base.device, struct panvk_device, vk)->g2_rec;

   rec_before_cmd(rec, cmd, REC_CALL_BEGIN);
   cmd->deferred.active = false;
   const VkResult result = rec->real.BeginCommandBuffer(commandBuffer, info);
   if (result != VK_SUCCESS || cmd->level != VK_COMMAND_BUFFER_LEVEL_PRIMARY || !cmd->cmd_queue.ctx)
      return result;
   if ((rec->mode & REC_NO_FORWARD) || ((rec->mode & REC_AUTO) && !rec_auto(rec)))
      return VK_SUCCESS;

   cmd->deferred.count = 0;
   cmd->deferred.chunk = REC_CHUNK;
   cmd->deferred.full = rec->mode & REC_WORKER ? rec_full : NULL;
   cmd->deferred.has_executor = rec->running;
   cmd->deferred.executor = rec->thread;
   cmd->deferred.handed = cmd->deferred.executed = NULL;
   cmd->deferred.active = true;
   return VK_SUCCESS;
}

static VKAPI_ATTR VkResult VKAPI_CALL
rec_EndCommandBuffer(VkCommandBuffer commandBuffer)
{
   VK_FROM_HANDLE(vk_command_buffer, cmd, commandBuffer);
   struct panvk_g2_rec *rec = container_of(cmd->base.device, struct panvk_device, vk)->g2_rec;

   if (!cmd->deferred.active)
      return rec->real.EndCommandBuffer(commandBuffer);
   if (rec->mode & REC_WORKER) {
      rec_push(rec, cmd, true);
      /* An error later on is reported by the submission. */
      return vk_command_buffer_get_record_result(cmd);
   }
   cmd->deferred.active = false;
   rec->stats.commands += cmd->deferred.count;
   const int64_t t0 = os_time_get_nano();
   vk_cmd_queue_execute(&cmd->cmd_queue, commandBuffer, &rec->real);
   rec->stats.execute_ns += os_time_get_nano() - t0;
   return rec->real.EndCommandBuffer(commandBuffer);
}

static VKAPI_ATTR VkResult VKAPI_CALL
rec_QueueSubmit2(VkQueue queue, uint32_t count, const VkSubmitInfo2 *submits, VkFence fence)
{
   VK_FROM_HANDLE(vk_queue, vk_queue, queue);
   struct panvk_g2_rec *rec = container_of(vk_queue->base.device, struct panvk_device, vk)->g2_rec;

   for (uint32_t i = 0; i < count; i++) {
      for (uint32_t j = 0; j < submits[i].commandBufferInfoCount; j++) {
         VK_FROM_HANDLE(vk_command_buffer, cmd,
                        submits[i].pCommandBufferInfos[j].commandBuffer);
         if (!cmd->deferred.active)
            continue;
         rec_wait(rec, cmd, &rec->stats.submit_wait_ns);
         const VkResult result = vk_command_buffer_get_record_result(cmd);
         if (result != VK_SUCCESS)
            return result;
      }
   }
   if (rec->mode & REC_STATS)
      rec_report(rec);
   return rec->real.QueueSubmit2(queue, count, submits, fence);
}

static VKAPI_ATTR VkResult VKAPI_CALL
rec_ResetCommandBuffer(VkCommandBuffer commandBuffer, VkCommandBufferResetFlags flags)
{
   VK_FROM_HANDLE(vk_command_buffer, cmd, commandBuffer);
   struct panvk_g2_rec *rec = container_of(cmd->base.device, struct panvk_device, vk)->g2_rec;

   rec_before_cmd(rec, cmd, REC_CALL_RESET);
   cmd->deferred.active = false;
   return rec->real.ResetCommandBuffer(commandBuffer, flags);
}

static VKAPI_ATTR void VKAPI_CALL
rec_UpdateDescriptorSets(VkDevice device, uint32_t write_count, const VkWriteDescriptorSet *writes,
                         uint32_t copy_count, const VkCopyDescriptorSet *copies)
{
   struct panvk_g2_rec *rec = rec_of(device);
   rec->stats.calls[REC_CALL_UPDATE]++;
   rec->real.UpdateDescriptorSets(device, write_count, writes, copy_count, copies);
}

/* Functions that only have to wait first: return type, name, kind, parameters, arguments. */
#define REC_WAITING(X)                                                                             \
   X(VkResult, ResetCommandPool, RESET,                                                            \
     (VkDevice device, VkCommandPool pool, VkCommandPoolResetFlags flags), (device, pool, flags))  \
   X(void, TrimCommandPool, RESET,                                                                 \
     (VkDevice device, VkCommandPool pool, VkCommandPoolTrimFlags flags), (device, pool, flags))   \
   X(void, FreeCommandBuffers, RESET,                                                              \
     (VkDevice device, VkCommandPool pool, uint32_t n, const VkCommandBuffer *cmds),               \
     (device, pool, n, cmds))                                                                      \
   X(VkResult, ResetDescriptorPool, FREE_SETS,                                                     \
     (VkDevice device, VkDescriptorPool pool, VkDescriptorPoolResetFlags flags),                   \
     (device, pool, flags))                                                                        \
   X(VkResult, FreeDescriptorSets, FREE_SETS,                                                      \
     (VkDevice device, VkDescriptorPool pool, uint32_t n, const VkDescriptorSet *sets),            \
     (device, pool, n, sets))                                                                      \
   X(void, FreeMemory, DESTROY,                                                                    \
     (VkDevice device, VkDeviceMemory x, const VkAllocationCallbacks *alloc), (device, x, alloc))  \
   REC_DESTROY(X, CommandPool)                                                                     \
   REC_DESTROY(X, DescriptorPool)                                                                  \
   REC_DESTROY(X, Buffer)                                                                          \
   REC_DESTROY(X, BufferView)                                                                      \
   REC_DESTROY(X, Image)                                                                           \
   REC_DESTROY(X, ImageView)                                                                       \
   REC_DESTROY(X, Sampler)                                                                         \
   REC_DESTROY(X, Pipeline)                                                                        \
   REC_DESTROY(X, PipelineLayout)                                                                  \
   REC_DESTROY(X, DescriptorSetLayout)                                                             \
   REC_DESTROY(X, DescriptorUpdateTemplate)                                                        \
   REC_DESTROY(X, ShaderEXT)                                                                       \
   REC_DESTROY(X, RenderPass)                                                                      \
   REC_DESTROY(X, Framebuffer)                                                                     \
   REC_DESTROY(X, QueryPool)                                                                       \
   REC_DESTROY(X, Event)
#define REC_DESTROY(X, type)                                                                       \
   X(void, Destroy##type, DESTROY,                                                                 \
     (VkDevice device, Vk##type x, const VkAllocationCallbacks *alloc), (device, x, alloc))

#define REC_DEFINE(ret, name, kind, params, args)                                                  \
   static VKAPI_ATTR ret VKAPI_CALL rec_##name params                                              \
   {                                                                                               \
      struct panvk_g2_rec *rec = rec_of(device);                                                   \
      rec_before(rec, NULL, REC_CALL_##kind);                                                            \
      return rec->real.name args;                                                                  \
   }
REC_WAITING(REC_DEFINE)

/* The worker may run on every core but the slowest kind: its creator may have tied itself, and what
 * it starts, to some. */
static void
rec_use_fast_cores(void)
{
#ifdef __linux__
   long khz[64] = {0}, slowest = 0, fastest = 0;
   cpu_set_t set;
   CPU_ZERO(&set);
   for (unsigned i = 0; i < ARRAY_SIZE(khz); i++) {
      char path[96];
      snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%u/cpufreq/cpuinfo_max_freq", i);
      FILE *f = fopen(path, "re");
      if (!f)
         break;
      if (fscanf(f, "%ld", &khz[i]) != 1)
         khz[i] = 0;
      fclose(f);
      slowest = slowest ? MIN2(slowest, khz[i]) : khz[i];
      fastest = MAX2(fastest, khz[i]);
   }
   for (unsigned i = 0; i < ARRAY_SIZE(khz); i++)
      if (khz[i] && (khz[i] > slowest || slowest == fastest))
         CPU_SET(i, &set);
   if (CPU_COUNT(&set))
      sched_setaffinity(0, sizeof(set), &set);
#endif
}

static int
rec_start(void *data)
{
   rec_use_fast_cores();
   return rec_thread(data);
}

void
panvk_g2_rec_init(struct panvk_device *dev)
{
   const unsigned option = debug_get_option_g2_record_thread();
   mesa_logi("panvk g2: record.thread=%d", option);
   const unsigned mode = option & REC_AUTO ? option | REC_WORKER : option;
   if (!(mode & (REC_SAME_THREAD | REC_WORKER)))
      return;
   /* Storage descriptors tell which images can stay compressed, which only works when commands are
    * recorded where and when the application calls them. */
   if (panvk_g2_afbc_storage(dev->vk.physical) >= 2) {
      mesa_logi("panvk record: off, afbc.storage is on");
      return;
   }

   struct panvk_g2_rec *rec = calloc(1, sizeof(*rec));
   if (!rec)
      return;
   rec->mode = mode;
   rec->real = dev->vk.dispatch_table;
   mtx_init(&rec->lock, mtx_plain);
   cnd_init(&rec->work);
   cnd_init(&rec->done);
   if (mode & REC_WORKER) {
      rec->running = u_thread_create(&rec->thread, rec_start, rec) == thrd_success;
      if (!rec->running) {
         mesa_logw("panvk record: no thread, recording on the application's");
         cnd_destroy(&rec->done);
         cnd_destroy(&rec->work);
         mtx_destroy(&rec->lock);
         free(rec);
         return;
      }
   }

   dev->cmd_dispatch = rec->real;
   struct vk_device_dispatch_table *t = &dev->vk.dispatch_table;
   if (!(mode & REC_NO_FORWARD))
      rec_use(t, &rec->real, (mode & REC_AUTO) && rec_forward_init(&rec->real)
                                ? &vk_cmd_forward_device_entrypoints : &vk_cmd_enqueue_if_deferred_device_entrypoints);
   t->BeginCommandBuffer = rec_BeginCommandBuffer;
   t->EndCommandBuffer = rec_EndCommandBuffer;
   t->ResetCommandBuffer = rec_ResetCommandBuffer;
   t->QueueSubmit2 = rec_QueueSubmit2;
   t->UpdateDescriptorSets = rec_UpdateDescriptorSets;
#define REC_SET(ret, name, kind, params, args) t->name = rec_##name;
   REC_WAITING(REC_SET)
   dev->g2_rec = rec;
   mesa_logi("panvk record: command buffers are recorded %s",
             mode & REC_AUTO ? "on the driver's thread when the application's is busy"
             : mode & REC_WORKER ? "on the driver's thread" : "at their end");
}

void
panvk_g2_rec_finish(struct panvk_device *dev)
{
   struct panvk_g2_rec *rec = dev->g2_rec;
   if (!rec)
      return;
   if (rec->running) {
      mtx_lock(&rec->lock);
      rec->stop = true;
      cnd_signal(&rec->work);
      mtx_unlock(&rec->lock);
      thrd_join(rec->thread, NULL);
   }
   dev->vk.dispatch_table = rec->real;
   cnd_destroy(&rec->done);
   cnd_destroy(&rec->work);
   mtx_destroy(&rec->lock);
   dev->g2_rec = NULL;
   free(rec);
}
