#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) flat in uint val;
layout(location = 0) out uint color;
#if POS /* two targets */
layout(location = 1) out uint color2;
#endif
void main()
{
   const uint s = slow(pc.iters, uint(gl_FragCoord.x));
#if SRC == 9
   color = val + s;
#elif SRC
   color = fetch(s);
#else
   color = pc.value + s;
#endif
#if POS
   color2 = color;
#endif
#if DST == 1
   store(pc.value + s);
#endif
}
