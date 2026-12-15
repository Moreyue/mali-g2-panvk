#version 450
#extension GL_EXT_shader_explicit_arithmetic_types_float16 : require
// TEX_DUAL value check, second part (tools/device/txdual.sh): a pair read in all eight
// components, a pair converted to 16 bits, a cube pair and a shadow pair.
layout(location = 0) out vec4 color;
vec2 scr() { vec2 p = gl_FragCoord.xy;
   return fract(p.yx * vec2(0.37109375, 0.61328125) + p.xy * vec2(0.123046875, 0.87890625)); }

layout(set = 0, binding = 0) uniform sampler2D t0;
layout(set = 0, binding = 1) uniform sampler2D t1;
layout(set = 0, binding = 2) uniform sampler2D t2;
layout(set = 0, binding = 3) uniform sampler2D t3;
layout(set = 0, binding = 4) uniform samplerCube c0;
layout(set = 0, binding = 5) uniform samplerCube c1;
layout(set = 0, binding = 6) uniform sampler2DShadow s0;
layout(set = 0, binding = 7) uniform sampler2DShadow s1;
void main() {
   vec2 p = scr();
   vec4 a = texture(t0, p);
   vec4 b = texture(t1, p);
   f16vec4 c = f16vec4(texture(t2, p.yx));
   f16vec4 d = f16vec4(texture(t3, p.yx));
   vec3 dir = vec3(p * 2.0 - 1.0, fract(gl_FragCoord.x * 0.0625) * 2.0 - 1.0);
   vec4 e = texture(c0, dir);
   vec4 f = texture(c1, dir);
   vec3 sc = vec3(p, fract(gl_FragCoord.y * 0.03125));
   float g = texture(s0, sc);
   float h = texture(s1, sc);
   vec4 cd = vec4(c * float16_t(0.75) + d.wzyx);
   color = a * vec4(1.0, 0.5, 0.25, 0.125) + b.wzyx * vec4(0.0625, 0.125, 0.25, 0.5) + cd
         + e * 0.375 + f.yxwz * 0.625 + vec4(g, h, g - h, g * h);
}
