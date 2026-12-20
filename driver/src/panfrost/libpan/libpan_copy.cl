/*
 * Copyright 2026 Google LLC
 * Copyright 2024 Valve Corporation
 * SPDX-License-Identifier: MIT
 */
#include "compiler/libcl/libcl.h"
#include "libpan_copy.h"

KERNEL(32)
panlib_fill(global uint32_t *address, uint32_t value)
{
   address[cl_global_id.x] = value;
}

KERNEL(32)
panlib_fill_uint4(global uint4 *address, uint a, uint b, uint c, uint d)
{
   address[cl_global_id.x] = (uint4)(a, b, c, d);
}

KERNEL(1)
panlib_fill_scalar(global uint32_t *address, uint32_t value)
{
   address[cl_global_id.x] = value;
}

KERNEL(1)
panlib_fill_uint4_scalar(global uint4 *address, uint a, uint b, uint c, uint d)
{
   address[cl_global_id.x] = (uint4)(a, b, c, d);
}

/* Shared body for the direct and indirect buffer->buffer copy kernels. Copies
 * the bulk of the buffer with 16-byte (uint4) chunks and the remaining up-to-3
 * words with 4-byte accesses. Each thread strides over the buffer so a capped
 * workgroup count still covers the whole copy.
 *
 * src, dst and size must be 4-byte aligned, a trailing partial word would be
 * dropped. The uint4 accesses inherit that 4-byte alignment, they are not
 * 16-byte aligned. The backend splits them where the hardware needs a wider
 * alignment.
 */
static inline void
panlib_copy_mem_body(uintptr_t dst, uintptr_t src, uint64_t size)
{
   uint64_t nthreads = (uint64_t)cl_num_groups.x * PANLIB_COPY_MEM_WG_SIZE;

   uint64_t chunks = size / PANLIB_COPY_MEM_CHUNK_SIZE;
   for (uint64_t i = cl_global_id.x; i < chunks; i += nthreads) {
      uint64_t o = i * PANLIB_COPY_MEM_CHUNK_SIZE;
      uint4 data = vload4(0, (global uint32_t *)(src + o));
      vstore4(data, 0, (global uint32_t *)(dst + o));
   }

   /* Remaining 1-3 words, one 32-bit word per thread. */
   uint64_t tail_base = chunks * PANLIB_COPY_MEM_CHUNK_SIZE;
   uint64_t words = (size - tail_base) / 4;
   for (uint64_t i = cl_global_id.x; i < words; i += nthreads) {
      uint64_t o = tail_base + i * 4;
      *(global uint32_t *)(dst + o) = *(global uint32_t *)(src + o);
   }
}

KERNEL(PANLIB_COPY_MEM_WG_SIZE)
panlib_copy_mem(global uchar *dst, global const uchar *src, uint64_t size)
{
   panlib_copy_mem_body((uintptr_t)dst, (uintptr_t)src, size);
}

#if PAN_ARCH >= 10
/* The workgroup count is derived from the copy size on the command stream
 * and may be capped, so each thread loops until the whole size is covered.
 */
KERNEL(PANLIB_COPY_MEM_WG_SIZE)
panlib_copy_mem_indirect(global const uint32_t *cmd)
{
   /* VkCopyMemoryIndirectCommandKHR is only guaranteed to be 4-byte
    * aligned, read it as 32-bit words.
    */
   uintptr_t src = upsample(cmd[1], cmd[0]);
   uintptr_t dst = upsample(cmd[3], cmd[2]);
   uint64_t size = upsample(cmd[5], cmd[4]);

   panlib_copy_mem_body(dst, src, size);
}
#endif

#if PAN_ARCH >= 10
/* Header of superblock (x, y) of an AFBC image with 16x16 superblocks and headers in 4x4 tiles
 * (64-bit texels): tiles row-major, Morton order inside a tile. */
static inline uint32_t
panlib_afbc_header_offset(uint32_t row_stride, uint32_t x, uint32_t y)
{
   uint32_t m = (x & 1) | (y & 1) << 1 | (x & 2) << 1 | (y & 2) << 2;

   return (y >> 2) * row_stride + (x >> 2) * 256 + m * 16;
}

/* Copies superblocks of a 64-bit AFBC format as they are, between images with the same
 * modifier, sixteen lanes per superblock. The destination payload goes to the slot the GPU would
 * use for that superblock (sparse body, 2048 bytes per superblock in header order); the header
 * is copied with its payload offset changed to it. A source header pointing outside the source
 * body becomes a zero header. */
KERNEL(64)
panlib_afbc_copy64(global uchar *dst, global const uchar *src, uint32_t dst_body,
                   uint32_t dst_row_stride, uint32_t src_row_stride, uint32_t src_body,
                   uint32_t src_end, uint32_t width_sb, uint32_t count, uint32_t src_x,
                   uint32_t src_y, uint32_t dst_x, uint32_t dst_y)
{
   uint32_t sb = cl_global_id.x >> 4, lane = cl_global_id.x & 15;

   if (sb >= count)
      return;

   uint32_t x = sb % width_sb, y = sb / width_sb;
   uint32_t so = panlib_afbc_header_offset(src_row_stride, src_x + x, src_y + y);
   uint32_t dof = panlib_afbc_header_offset(dst_row_stride, dst_x + x, dst_y + y);
   uint4 h = vload4(0, (global const uint32_t *)(src + so));
   uint64_t w0 = upsample(h.y, h.x), w1 = upsample(h.w, h.z);

   /* Sixteen 6-bit subblock sizes from bit 32, in units of two bytes; 1 is an uncompressed
    * subblock (4x4x8 bytes), a first size of 0 a solid colour held in the header. */
   if ((w0 >> 32) & 63) {
      uint32_t size = 0;

      for (uint32_t i = 0; i < 16; i++) {
         uint32_t bit = 32 + i * 6;
         uint64_t v = bit + 6 <= 64 ? w0 >> bit :
                      bit >= 64     ? w1 >> (bit - 64) :
                                      (w0 >> bit) | (w1 << (64 - bit));
         uint32_t s = v & 63;

         size += s == 1 ? 128 : s * 2;
      }
      size = min((size + 15) & ~15u, 2048u);

      if (h.x < src_body || h.x > src_end - size) {
         h = (uint4)(0, 0, 0, 0);
      } else {
         uint32_t slot = dst_body + (dof >> 4) * 2048;

         for (uint32_t o = lane * 16; o < size; o += 256)
            vstore4(vload4(0, (global const uint32_t *)(src + h.x + o)), 0,
                    (global uint32_t *)(dst + slot + o));
         h.x = slot;
      }
   }
   if (lane == 0)
      vstore4(h, 0, (global uint32_t *)(dst + dof));
}
#endif
