/*
 * Copyright 2026 mali-g2-project
 * SPDX-License-Identifier: MIT
 */

#ifndef PANVK_G2_REC_H
#define PANVK_G2_REC_H

#include <stdbool.h>

#include "vulkan/vulkan_core.h"

struct panvk_device;

/* Recording on a thread of the driver. The commands of a primary command buffer are only copied on
 * the application's thread (vk_cmd_enqueue_if_deferred_Cmd*), and a worker turns them into command
 * streams while the application goes on. vkQueueSubmit waits for the rest, so nothing behind it
 * changes. For applications that record everything on one thread and are held back by it.
 *
 * PANVK_G2_RECORD_THREAD (debug.mesa.panvk.g2.record.thread), default 8. TOTKDroid's one render thread
 * records 4000 draws a frame outdoors: 41-43 -> 47-48 fps (2.69 section 140).
 *   0  nothing is touched
 *   1  commands are copied and executed on the same thread in vkEndCommandBuffer (test: what the
 *      copies cost, and whether late execution changes anything)
 *   2  the worker executes them
 *   +4 a line of statistics every 1000 submissions
 *   8  automatic: the worker takes the command buffers of a thread that is busy at least 75% of the time over 1.5 s, and
 *      gives them back when the two would do with 60% of one core for 3 s, or when it has next to nothing to do
 *      (45% and 30% outside Android)
 */
void panvk_g2_rec_init(struct panvk_device *dev);
void panvk_g2_rec_finish(struct panvk_device *dev);

/* Whether primary command buffers of this device need a command queue. */
bool panvk_g2_rec_enabled(const struct panvk_device *dev);

#endif
