/* SRC: where the shader reads its value. 0 nowhere, 1 storage buffer (after the slow loop), 2 storage buffer at a
 * constant offset, 3 uniform buffer (after the loop), 4 uniform buffer at a constant offset, 5 through an address,
 * 6 texture, 7 vertex attribute, 8 index buffer or indirect arguments, 9 varying, 10 size of an indirect dispatch,
 * 11 depth image. */
#if SRC == 5
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
#endif
layout(push_constant) uniform Pc {
   uint value; uint vs_iters; uint iters; uint magic;
   uint expect; uint slot; uvec2 from;
   uvec2 to; uvec2 addr;
   float z;
} pc;
/* Takes a while and gives 0, which is only known by running it. */
uint slow(uint n, uint seed)
{
   uint a = seed;
   for (uint i = 0u; i < n; i++)
      a = a * 1664525u + 1013904223u;
   return a == pc.magic ? 1u : 0u;
}
#if SRC == 1 || SRC == 2
layout(std430, set = 0, binding = 0) readonly buffer X { uint w[]; } x;
#elif SRC == 3 || SRC == 4
layout(std140, set = 0, binding = 1) uniform U { uvec4 w[4]; } u;
#elif SRC == 5
layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer Ref { uint w[]; };
#elif SRC == 6
layout(set = 0, binding = 4) uniform usampler2D tex;
#elif SRC == 11
layout(set = 0, binding = 4) uniform sampler2D tex;
#endif
#if DST == 1
layout(std430, set = 0, binding = 2) writeonly buffer D { uint w[]; } d;
/* A cell: indices, indirect arguments and the plain value, all made from v. */
void store(uint v)
{
   d.w[0] = 3u * v; d.w[1] = 3u * v + 1u; d.w[2] = 3u * v + 2u;
   d.w[4] = 3u; d.w[5] = 1u; d.w[6] = 3u * v; d.w[7] = 0u;
   d.w[8] = v;
   d.w[12] = 1u + v % 5u; d.w[13] = 1u; d.w[14] = 1u;
}
#endif
#if (SRC >= 1 && SRC <= 6) || SRC == 10 || SRC == 11
uint fetch(uint s)
{
#if SRC == 1
   return x.w[8u + s];
#elif SRC == 2
   return x.w[8] + s;
#elif SRC == 3
   return u.w[2u + s].x;
#elif SRC == 4
   return u.w[2].x + s;
#elif SRC == 5
   return Ref(pc.addr).w[8] + s;
#elif SRC == 10
   return gl_NumWorkGroups.x + s;
#elif SRC == 11
   return uint(texelFetch(tex, ivec2(pc.from + s), 0).x * 65535.0 + 0.5);
#else
   return texelFetch(tex, ivec2(pc.from + s), 0).x;
#endif
}
#endif
