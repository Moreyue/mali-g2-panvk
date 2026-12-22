#version 450
layout(location = 0) out uint o;
layout(set = 0, binding = 0) buffer B { uint n; } b;
void main() {
   uint v = uint(gl_FragCoord.x);
#ifdef SLOW
   for (uint i = 0u; i < 3000u; i++) v = v * 1664525u + 1013904223u + (v >> 7);
#endif
#ifdef STORE
   atomicAdd(b.n, 1u);
#endif
   o = v;
}
