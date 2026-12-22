#version 450
#extension GL_GOOGLE_include_directive : require
#include "pattern.glsl"
#ifdef UINT
layout(location = 0) out uvec4 color;
void main() { color = pattern(ivec2(gl_FragCoord.xy)); }
#else
layout(location = 0) out vec4 color;
#ifdef STORE
layout(set = 0, binding = 0) uniform writeonly image2D target;
#endif
void main()
{
   ivec2 at = ivec2(gl_FragCoord.xy);
   color = vec4(pattern(at)) / 255.0;
#ifdef STORE
   if (stored(at)) imageStore(target, at, color.wzyx);
#endif
}
#endif
