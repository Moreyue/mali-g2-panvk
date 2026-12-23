#version 450
// Pass A: slow fragment (pc.loops iterations of an integer recurrence whose result is masked with pc.zero == 0).
layout(push_constant) uniform Params { uint w; uint loops; uint zero; uint layers; } pc;
layout(location = 0) flat in uint cell;
layout(location = 0) out uint col;
void main() {
   uvec2 p = uvec2(gl_FragCoord.xy);
   uint s = p.x;
   for (uint i = 0u; i < pc.loops; i++)
      s = s * 1664525u + 1013904223u;
   col = 0xA0000000u ^ (cell << 20) ^ (p.y << 10) ^ p.x ^ (s & pc.zero);
}
