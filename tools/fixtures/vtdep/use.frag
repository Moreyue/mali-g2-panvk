#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) flat in uint val;
layout(location = 0) out uint color;
#ifdef FS_UBO
layout(std140, set = 0, binding = 1) uniform U { uvec4 w[4]; } u;
#elif defined(SLOW_READ) || defined(LOAD)
layout(std430, set = 0, binding = 0) readonly buffer X { uint w[]; } x;
#elif defined(SLOW_HOST)
layout(std430, set = 0, binding = 6) volatile readonly buffer H { uint w[]; } h;
#elif defined(FROM_TEX)
layout(set = 0, binding = 3) uniform usampler2D from;
#endif
void main()
{
#ifdef FS_UBO
   color = u.w[2].x;
#elif defined(SLOW_READ)
   color = x.w[8u + slow(3u)];
#elif defined(SLOW_HOST) /* keeps loading the cache line the host writes next to */
   uint a = pc.value;
   for (uint i = 0u; i < pc.iters; i++)
      a = a * 1664525u + 1013904223u + h.w[0];
   color = a == pc.magic ? 1u : 0u;
#elif defined(VALUE)
   color = pc.value + slow(pc.value);
#elif defined(FROM_TEX)
#ifdef SLOW
   color = texelFetch(from, ivec2(pc.step + slow(3u), 0), 0).x;
#else
   color = texelFetch(from, ivec2(pc.step, 0), 0).x;
#endif
#elif defined(LOAD)
   /* Not a constant offset, so it is never copied by the command stream. */
   color = x.w[8u + uint(gl_FragCoord.y)];
#else
   color = val;
#endif
}
