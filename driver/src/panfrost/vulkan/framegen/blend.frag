/*
 * Copyright 2026 mali-g2-project
 * SPDX-License-Identifier: MIT
 *
 * The frame in between: what the previous frame shows at p - d and the new one at p + d, over the
 * vectors of the blocks around the pixel, weighted by how well the two agree.
 */
#version 450

layout(binding = 0) uniform sampler2D previous;
layout(binding = 1) uniform sampler2D current;
layout(binding = 2) uniform sampler2D flow;
layout(binding = 3) readonly buffer totals {
   uint difference;
   uint moving;
};

layout(push_constant) uniform params {
   vec2 pixel;      /* 1 / size of the frame */
   vec2 block;      /* 1 / pixels per vector */
   ivec2 grid;
   uint cut;        /* total difference from which the two frames have nothing in common */
   int show;        /* 1: the vectors as colours */
};

layout(location = 0) out vec4 colour;

vec3 sum = vec3(0.0);
float weights = 0.0;

void
add(vec3 a, vec3 b, float weight)
{
   const float apart = dot(abs(a - b), vec3(0.4, 0.4, 0.2));
   const float w = weight * (exp2(apart * -48.0) + 1e-4);
   sum += (a + b) * (0.5 * w);
   weights += w;
}

void
along(vec2 p, vec2 d, float weight)
{
   const vec2 at = (p - d) * pixel, bt = (p + d) * pixel;
   const vec3 a = textureLod(previous, at, 0.0).rgb, b = textureLod(current, bt, 0.0).rgb;
   /* Past the edge of one frame only the other one knows. */
   const bool a_in = at == clamp(at, 0.0, 1.0), b_in = bt == clamp(bt, 0.0, 1.0);
   if (a_in && b_in)
      add(a, b, weight);
   else if (a_in)
      add(a, a, weight * 0.25);
   else if (b_in)
      add(b, b, weight * 0.25);
}

void
main()
{
   const vec2 p = gl_FragCoord.xy;
   const vec4 a0 = texelFetch(previous, ivec2(p), 0);
   const vec4 b0 = texelFetch(current, ivec2(p), 0);
   const vec3 still = abs(a0.rgb - b0.rgb);

   const vec2 g = p * block - 0.5;
   const ivec2 i = ivec2(floor(g));
   const vec2 f = g - vec2(i);
   const ivec2 last = grid - 1;
   const vec2 v00 = texelFetch(flow, clamp(i, ivec2(0), last), 0).xy;
   const vec2 v10 = texelFetch(flow, clamp(i + ivec2(1, 0), ivec2(0), last), 0).xy;
   const vec2 v01 = texelFetch(flow, clamp(i + ivec2(0, 1), ivec2(0), last), 0).xy;
   const vec2 v11 = texelFetch(flow, clamp(i + ivec2(1, 1), ivec2(0), last), 0).xy;
   const vec2 v = mix(mix(v00, v10, f.x), mix(v01, v11, f.x), f.y);

   if (show != 0) {
      colour = vec4(clamp(vec3(0.5) + vec3(v, 0.0) / 32.0, 0.0, 1.0), 1.0);
      return;
   }
   /* Nothing changed here (menus, text, letterbox), or everything did. */
   if (max(max(still.r, still.g), still.b) < 0.009 || difference > cut) {
      colour = b0;
      return;
   }

   along(p, v, 1.0);
   const vec2 spread = max(max(abs(v00 - v), abs(v10 - v)), max(abs(v01 - v), abs(v11 - v)));
   if (max(spread.x, spread.y) > 0.75) {
      /* The edge of something moving: let the pixel choose between its neighbours' vectors. */
      along(p, v00, (1.0 - f.x) * (1.0 - f.y));
      along(p, v10, f.x * (1.0 - f.y));
      along(p, v01, (1.0 - f.x) * f.y);
      along(p, v11, f.x * f.y);
   }
   add(a0.rgb, b0.rgb, 0.25);
   colour = vec4(sum / weights, b0.a);
}
