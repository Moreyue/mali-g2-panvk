#version 450
// Sampling rate of a texture format (vulkan_fsrun, tools/device/bcrate.sh): eight bilinear lookups per pixel at one
// texel per pixel, spread over the texture. With a 64x64 texture they stay in the texture cache (decode and filter
// rate), with a large one they do not (bandwidth).
layout(location = 0) out vec4 color;
layout(set = 0, binding = 0) uniform sampler2D t;
void main()
{
   const vec2 s = 1.0 / vec2(textureSize(t, 0));
   vec4 sum = vec4(0.0);
   for (int i = 0; i < 8; i++)
      sum += textureLod(t, fract((gl_FragCoord.xy + 0.25) * s + float(i) * vec2(0.3125, 0.4375)), 0.0);
   color = sum * 0.125;
}
