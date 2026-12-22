#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) flat out uint val;
#if SRC == 7
layout(location = 0) in uint in_val;
#endif
void main()
{
   const uint i = uint(gl_VertexIndex) % 3u;
   gl_Position = vec4(i == 1u ? 3.0 : -1.0, i == 2u ? 3.0 : -1.0, pc.z, 1.0);
   uint r = pc.value;
#if SRC || DST
   const uint s = slow(pc.vs_iters, i);
#endif
#if SRC == 7
   r = in_val + s;
#elif SRC == 8
   r = uint(gl_VertexIndex) / 3u + s;
#elif SRC
   r = fetch(s);
#endif
#if DST == 1
   store(pc.value + s);
#endif
#if POS /* a wrong value moves the triangle away: the pixel keeps what it had */
   if (r != pc.expect)
      gl_Position = vec4(-3.0, -3.0, 0.0, 1.0);
#endif
   val = r;
}
