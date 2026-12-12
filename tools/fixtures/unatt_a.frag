#version 450
// Pass 2 (modes 0, 1, 2, 4 part 1): single output, colour 0 = gA. Colour 1 is not written.
layout(push_constant) uniform Params { uint k; float w; float h; float z; vec4 rect; uint gradient; } pc;
layout(location = 0) out vec4 c0;
uint hash(uint v) {
   v ^= v >> 16; v *= 0x7feb352du; v ^= v >> 15; v *= 0x846ca68bu; v ^= v >> 16;
   return v;
}
uint f(uvec2 p, uint k, uint salt) {
   return hash(p.x * 0x9e3779b1u ^ p.y * 0x85ebca77u ^ k * 0xc2b2ae3du ^ salt);
}
void main() {
   uvec2 p = uvec2(gl_FragCoord.xy);
   c0 = unpackUnorm4x8(f(p, pc.k, 0x3333u));
   if (pc.gradient != 0u)
      c0 = vec4(1.0 - gl_FragCoord.x / pc.w, gl_FragCoord.y / pc.h, 0.5, 1.0);
}
