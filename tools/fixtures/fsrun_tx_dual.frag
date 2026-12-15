#version 450
// TEX_DUAL value check (PAN_G2_ISEL bit 20): pairs of lookups with the same coordinates in
// different textures, with full, partial and single-component reads, so the fused and the
// unfused compile must give the same image (tools/device/txdual.sh).
layout(location = 0) out vec4 color;
vec2 scr() { vec2 p = gl_FragCoord.xy;
   return fract(p.yx * vec2(0.37109375, 0.61328125) + p.xy * vec2(0.123046875, 0.87890625)); }

layout(set = 0, binding = 0) uniform sampler2D t0;
layout(set = 0, binding = 1) uniform sampler2D t1;
layout(set = 0, binding = 2) uniform sampler2D t2;
layout(set = 0, binding = 3) uniform sampler2D t3;
layout(set = 0, binding = 4) uniform sampler2D t4;
layout(set = 0, binding = 5) uniform sampler2D t5;
void main() {
   vec2 p = scr();
   vec4 a = texture(t0, p);
   vec4 b = texture(t1, p);
   vec4 c = textureLod(t2, p * 0.5, 0.0);
   vec4 d = textureLod(t3, p * 0.5, 0.0);
   vec4 e = texture(t4, p.yx, 0.5);
   vec4 f = texture(t5, p.yx, 0.5);
   color = vec4(a.x + 2.0 * b.w + e.y, a.w - b.y + f.x,
                c.y + 3.0 * d.x - e.w, a.z * d.z + b.x * c.w + f.z);
}
