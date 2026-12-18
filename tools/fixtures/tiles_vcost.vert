#version 450
// A grid of G x G quads (6 G G vertices, not indexed) whose position is cheap and whose four vec4 varyings (64
// bytes, so the hardware may defer them) cost as much as the line marked BODY. tools/vcost-build.sh replaces that
// line, written out instead of looped so that both drivers get straight-line code: a<N> is N scalar multiply-adds
// on vertex data, d<N> is N vec4 uniform reads at an offset only the vertex knows (a load on both drivers), s<N>
// is N reads at constant offsets (a driver may read them once per draw). Run with MALI_G2_TILES_VERTICES.
#define G 48
layout(set = 0, binding = 0) uniform U { vec4 d[256]; } u;
layout(location = 0) out vec4 v[4];
void main() {
   int q = gl_VertexIndex / 6, c = gl_VertexIndex % 6, o = gl_VertexIndex >> 20;
   vec2 p = vec2(q % G, q / G) + vec2(c == 1 || c == 2 || c == 4, c == 2 || c == 4 || c == 5);
   gl_Position = vec4(p * (2.0 / float(G)) - 1.0, 0.5, 1.0);
   vec4 s = vec4(p, p.yx) * 0.01;
   //BODY
   for (int i = 0; i < 4; i++) v[i] = s + float(i) + float(o);
}
