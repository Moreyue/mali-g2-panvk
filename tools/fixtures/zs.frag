#version 450
#if DEPTH_LAYOUT == 1
layout(depth_unchanged) out float gl_FragDepth;
#elif DEPTH_LAYOUT == 2
layout(depth_greater) out float gl_FragDepth;
#elif DEPTH_LAYOUT == 3
layout(depth_less) out float gl_FragDepth;
#endif
layout(push_constant) uniform Params { uint seed; uint discard_enabled; } pc;
layout(location = 0) out uint color;
void main()
{
   uvec2 p = uvec2(gl_FragCoord.xy);
   color = 0x12340000u | ((p.x + pc.seed) & 255u) | ((p.y & 255u) << 8);
#ifdef PREPARE
   gl_FragDepth = float(1u + ((p.y + pc.seed) % 3u)) * 0.25;
   color = 0u;
#else
   if (pc.discard_enabled != 0u && ((p.x + p.y + pc.seed) & 3u) == 0u)
      discard;
   float delta = float((p.x + pc.seed) & 1u) * 0.25;
#if DEPTH_LAYOUT == 1
   gl_FragDepth = gl_FragCoord.z;
#elif DEPTH_LAYOUT == 2
   gl_FragDepth = gl_FragCoord.z + delta;
#elif DEPTH_LAYOUT == 3
   gl_FragDepth = gl_FragCoord.z - delta;
#else
   gl_FragDepth = gl_FragCoord.z + (((p.x + pc.seed) & 2u) == 0u ? delta : -delta);
#endif
#endif
}
