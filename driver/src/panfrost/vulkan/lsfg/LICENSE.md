# License of this folder: GPL-3.0-or-later

The files here are Lossless Scaling frame generation (LSFG) as [TOTKDroid](https://github.com/mamcjr/TOTKDroid)
v0.5.3-beta carries it (`runtime/nvn/vulkan/lsfg`). TOTKDroid took them from Swap2-Native, a C port of
[Eden](https://git.eden-emu.dev/eden-emu/eden)'s frame generation
(`src/video_core/frame_gen/{lossless_dll,lsfg_translate}.cpp`, `src/video_core/renderer_vulkan/present/lsfg_*.cpp`),
which builds on [lsfg-vk](https://github.com/PancakeTAS/lsfg-vk). They are licensed GPL-3.0-or-later, and so is this
folder. Each file keeps its SPDX copyright lines (Eden Emulator Project 2026, lsfg-vk 2025). The full license text is
[COPYING](COPYING).

panvk's changes (2026-12-20):

- `lsfg_host.h` is new. It stands in for TOTKDroid's header of the same name: the driver's own functions from the
  device's dispatch table, the device and queue, a memory type finder, a barrier, the log and the floating point mode
  around the compiles.
- `lsfg_chain.c`: the `#include` of TOTKDroid's `vk_fpenv.h` is gone, the clear of the blank image goes through the
  table, and the blank image is used unless the host says null descriptors are on (`V.null_desc`). It can also read
  the frames where they are: `lsfg_chain_frames` takes views of the swapchain images, and `lsfg_chain_shared_at` /
  `lsfg_chain_generate_at` run the two halves on those views by index (their descriptor sets are made on first use).
  `lsfg_chain_shared` / `lsfg_chain_generate` keep the copied-in path. The descriptor pool is larger to hold those
  sets (`DESCRIPTORS_PER_TYPE` 6144, more sets).
- `lsfg.h` declares those three functions and `LSFG_MAX_VIEWS`.
- `lsfg_dll.c` is unchanged.

The rest of the driver is MIT. The Android build of panvk links these files with `-Dpanvk-g2-lsfg=true`
(`src/panfrost/vulkan/meson.build`). A `libvulkan_panfrost.so` built that way is a combined work under GPL-3.0-or-later
as a whole. Built without it, none of this folder is in the driver and its frame generation has no LSFG mode.

The shaders are not here and never are. They are read at run time from the user's own copy of `Lossless.dll`
(Lossless Scaling, proprietary), which is not part of this repository or of any driver build.
