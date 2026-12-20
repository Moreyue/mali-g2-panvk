#version 460
// PAN_G2_UNIFORM_SELECT: texture fetches decoded the way Lost Odyssey Recomp translates them (sign mode and swizzle of
// every channel in one uniform word), material math behind flags, an alpha test. tools/device/usel.sh runs it with many
// words, with the option off and on; the images must be the same.
// The selects are written with sel(): glslang makes a branch of "?:", and those the compiler keeps anyway.
#extension GL_EXT_buffer_reference : require
layout(buffer_reference, std430) readonly restrict buffer Words { uint w[8]; uint flags; float ref; uint pad[2]; vec4 c[8]; };
layout(push_constant) uniform P { Words u; };
layout(binding = 0) uniform sampler2D t0;
layout(binding = 1) uniform sampler2D t1;
layout(binding = 2) uniform sampler2D t2;
layout(binding = 3) uniform sampler2D t3;
layout(binding = 4) uniform sampler2D t4;
layout(binding = 5) uniform sampler2D t5;
layout(binding = 6) uniform sampler2D t6;
layout(location = 0) out vec4 o;

float sel(bool c, float a, float b) { return mix(b, a, c); }
float gamma(float x) {
   x = clamp(x, 0.0, 1.0);
   float s = sel(x < 0.25, 1.0, sel(x < 0.375, 2.0, sel(x < 0.75, 4.0, 8.0)));
   float b = sel(x < 0.25, 0.0, sel(x < 0.375, -64.0, sel(x < 0.75, -256.0, -1024.0)));
   float v = x * 1024.0 * s + b;
   return (v + floor(v * s * (1.0 / 1024.0))) * (1.0 / 1023.0);
}
float decode(float x, uint word, uint c) {
   uint mode = (word >> (2u * c)) & 3u;
   return sel(mode == 3u, gamma(x), sel(mode == 2u, x * 2.0 - 1.0, x));
}
float swz(vec4 v, uint word, uint c) {
   uint s = (word >> (8u + 3u * c)) & 7u;
   return sel(s < 4u, sel(s < 2u, sel(s < 1u, v.x, v.y), sel(s < 3u, v.z, v.w)), sel(s == 5u, 1.0, 0.0));
}
vec4 fetch(vec4 v, uint word) {
   v = vec4(decode(v.x, word, 0u), decode(v.y, word, 1u), decode(v.z, word, 2u), decode(v.w, word, 3u));
   return vec4(swz(v, word, 0u), swz(v, word, 1u), swz(v, word, 2u), swz(v, word, 3u));
}

void main() {
   vec2 p = gl_FragCoord.xy / 256.0;
   vec4 n = fetch(texture(t0, p) * 1.2 - 0.1, u.w[0]);
   vec4 a = fetch(texture(t1, p + n.xy * 0.1), u.w[1]);
   vec4 b = fetch(texture(t2, p * 2.0), u.w[2]);
   vec4 c = fetch(texture(t3, p * 3.0 + a.zw * 0.05), u.w[3]);
   vec4 d = fetch(texture(t4, p.yx), u.w[4]);
   vec4 e = fetch(texture(t5, p.yx * 1.5), u.w[5]);
   vec4 f = fetch(texture(t6, p * 0.5), u.w[6]);
   vec4 k = a * u.c[0] + b * u.c[1] * n.w;
   if (k.w < u.ref && (u.flags & 1u) != 0u) discard;
   vec3 l = normalize(n.xyz * u.c[2].xyz + u.c[3].xyz + 0.01);
   vec3 m = pow(abs(dot(l, normalize(d.xyz + 0.02))) * c.xyz + 0.001, u.c[4].xyz + e.w) + e.xyz * u.c[5].xyz;
   vec3 q = mix(k.xyz, m, f.x) * f.w + exp2(-m * u.c[6].xyz) * c.w;
   o.x = sel((u.flags & 16u) == 0u, q.x * (d.w + u.c[7].x) + sqrt(abs(m.x * b.y + e.z)) * f.y, u.c[7].x);
   o.y = sel((u.flags & 16u) == 0u, q.y * (d.w + u.c[7].y) + sqrt(abs(m.y * b.z + e.x)) * f.z, u.c[7].y);
   o.z = sel((u.flags & 16u) == 0u, q.z * (d.w + u.c[7].z) + sqrt(abs(m.z * b.x + e.y)) * f.x, u.c[7].z);
   o.w = sel((u.flags & 4u) != 0u, k.w * u.c[7].w, sel((u.flags & 8u) != 0u, gamma(k.w), k.w));
}
