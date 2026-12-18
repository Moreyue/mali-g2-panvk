#version 450
// A 48 x 48 grid whose W is different for every vertex and, with MALI_G2_TILES_PASS_INSTANCE, every pass, and a
// noperspective varying that is the pixel position. The driver multiplies it by W here and divides in the fragment
// shader; a stale or foreign W (PAN_G2_LINK_VARY bit 4 reads it back from the position record) moves the value.
#define G 48
layout(location = 0) noperspective out vec2 at;
layout(location = 1) out float plain;
void main() {
   int q = gl_VertexIndex / 6, c = gl_VertexIndex % 6;
   vec2 p = (vec2(q % G, q / G) + vec2(c == 1 || c == 2 || c == 4, c == 2 || c == 4 || c == 5)) / float(G);
   uint h = uint(gl_VertexIndex) * 2654435761u ^ uint(gl_InstanceIndex) * 3266489917u;
   h = (h ^ (h >> 15)) * 2246822519u;
   float w = 1.0 + 7.0 * float((h >> 12) & 1023u) / 1023.0;
   gl_Position = vec4(p * 2.0 - 1.0, 0.5, 1.0) * w;
   at = p;
   plain = 1.0;
}
