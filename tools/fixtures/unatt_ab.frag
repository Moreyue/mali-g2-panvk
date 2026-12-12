#version 450
// Pass 2 (mode 3, mode 4 part 2): colour 0 = hA, colour 1 = hB; depth comes from the geometry.
layout(push_constant) uniform Params { uint k; float w; float h; float z; vec4 rect; uint gradient; } pc;
layout(location = 0) out vec4 c0;
layout(location = 1) out vec4 c1;
uint hash(uint v) {
   v ^= v >> 16; v *= 0x7feb352du; v ^= v >> 15; v *= 0x846ca68bu; v ^= v >> 16;
   return v;
}
uint f(uvec2 p, uint k, uint salt) {
   return hash(p.x * 0x9e3779b1u ^ p.y * 0x85ebca77u ^ k * 0xc2b2ae3du ^ salt);
}
void main() {
   uvec2 p = uvec2(gl_FragCoord.xy);
   c0 = unpackUnorm4x8(f(p, pc.k, 0x4444u));
   c1 = unpackUnorm4x8(f(p, pc.k, 0x5555u));
   if (pc.gradient != 0u) {
      vec2 t = gl_FragCoord.xy / vec2(pc.w, pc.h);
      c0 = vec4(t.y, 1.0 - t.x, 0.5, 1.0);
      c1 = vec4(1.0 - t.y, t.x, 0.5, 1.0);
   }
}
