#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) flat out uint val;
#if MODE == 0
layout(location = 0) in uint in_val;
#elif MODE == 3
layout(std140, set = 0, binding = 1) uniform U { uvec4 w[4]; } u;
#elif MODE == 4 || MODE == 6
layout(std430, set = 0, binding = 0) buffer X { uint w[]; } x;
#elif MODE == 8
layout(set = 0, binding = 3) uniform usampler2D tex;
#elif MODE == 7
layout(std430, set = 0, binding = 0) buffer X { uint w[]; } x;
layout(std430, set = 0, binding = 2) buffer Y { uint w[]; } y;
#endif
void main()
{
   const uint i = uint(gl_VertexIndex) % 3u;
   gl_Position = vec4(i == 1u ? 3.0 : -1.0, i == 2u ? 3.0 : -1.0, 0.0, 1.0);
   val = 5u;
#if MODE == 0
   val = in_val;
#elif MODE == 1 /* the index buffer or the indirect arguments carry the value */
   val = uint(gl_VertexIndex) / 3u;
#elif MODE == 3
   val = u.w[2].x;
#elif MODE == 4
   val = x.w[8];
#elif MODE == 8
   val = texelFetch(tex, ivec2(0), 0).x;
#elif MODE == 6 /* writes what an earlier fragment shader reads */
   x.w[8] = 0xdeadu;
#elif MODE == 7
   y.w[8] = x.w[8] + 1u;
#endif
#if MODE == 0 || MODE == 1 || MODE == 3 || MODE == 4 || MODE == 8
   /* The hardware may shade varyings much later than positions: let the position depend on the
    * value too. A stale one moves the triangle off the target and the pixel keeps what it had. */
   if (val != pc.value)
      gl_Position = vec4(-3.0, -3.0, 0.0, 1.0);
#endif
}
