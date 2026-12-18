#version 450
// N vec4 varyings (16 N bytes per vertex) on the full-screen triangle, to find the varying size at which
// the hardware stops deferring the varying shader (PRIM_VISIBLE_DVS, 2.69 section 125).
#ifndef N
#define N 4
#endif
layout(location = 0) out vec4 v[N];
void main() {
   vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
   gl_Position = vec4(p * 2.0 - 1.0, 0.5, 1.0);
   for (int i = 0; i < N; i++) v[i] = vec4(p, float(i), float(gl_VertexIndex)) * (1.0 / 16.0);
}
