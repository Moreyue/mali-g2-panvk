#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) flat in uint val;
layout(location = 0) out uint color;
#ifdef FS_UBO
layout(std140, set = 0, binding = 1) uniform U { uvec4 w[4]; } u;
#elif defined(SLOW_READ)
layout(std430, set = 0, binding = 0) readonly buffer X { uint w[]; } x;
#endif
void main()
{
#ifdef FS_UBO
   color = u.w[2].x;
#elif defined(SLOW_READ)
   color = x.w[8u + slow(3u)];
#else
   color = val;
#endif
}
