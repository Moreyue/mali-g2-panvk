#version 450
// Pass 1: colour 0 = fA, colour 1 = fB, depth = fZ = (2 * ((x*7 + y*13 + k) & 255) + 1) / 512.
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
   c0 = unpackUnorm4x8(f(p, pc.k, 0x1111u));
   c1 = unpackUnorm4x8(f(p, pc.k, 0x2222u));
   gl_FragDepth = float(2u * ((p.x * 7u + p.y * 13u + pc.k) & 255u) + 1u) / 512.0;
   if (pc.gradient != 0u) {
      vec2 t = gl_FragCoord.xy / vec2(pc.w, pc.h);
      c0 = vec4(t.x, t.y, 0.25, 1.0);
      c1 = vec4(t.y, t.x, 0.75, 1.0);
      gl_FragDepth = 0.25 + 0.5 * t.x;
   }
}
