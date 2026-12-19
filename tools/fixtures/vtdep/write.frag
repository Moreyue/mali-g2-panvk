#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(std430, set = 0, binding = 0) buffer X { uint w[]; } x;
layout(std430, set = 0, binding = 2) buffer Y { uint w[]; } y;
layout(location = 0) out uint color;
void main()
{
#ifdef CHAIN
   x.w[8] = y.w[8 + slow(5u)] + 1u;
#else
   const uint v = pc.value + slow(pc.value);
   x.w[0] = 3u * v; x.w[1] = 3u * v + 1u; x.w[2] = 3u * v + 2u;
   x.w[4] = 3u; x.w[5] = 1u; x.w[6] = 3u * v; x.w[7] = 0u;
   x.w[8] = v;
#endif
   color = 1u;
}
