#version 450
// Pass B: instance = one 8x4 pixel rectangle (two triangles) of a 1024x1024 image. 32768 rectangles per layer, a
// layer covers the whole image, rectangles are scattered by an odd multiplier. Later layers are nearer (smaller z),
// so the last layer wins every pixel under depth test LESS and in painter's order alike. 8 flat vec4 varyings.
layout(push_constant) uniform Params { uint w; uint loops; uint zero; uint layers; } pc;
layout(location = 0) flat out vec4 v[8];
const vec2 corner[6] = vec2[6](vec2(0, 0), vec2(1, 0), vec2(0, 1), vec2(1, 0), vec2(1, 1), vec2(0, 1));
void main() {
   uint inst = uint(gl_InstanceIndex);
   uint layer = inst >> 15;
   uint rect = ((inst & 32767u) * 12347u + layer * 977u) & 32767u;
   uint rx = rect & 127u, ry = rect >> 7;
   vec2 px = vec2(float(rx * 8u), float(ry * 4u)) + corner[gl_VertexIndex] * vec2(8.0, 4.0);
   float z = 0.5 * float(pc.layers - layer) / float(pc.layers + 1u);
   gl_Position = vec4(px / float(pc.w) * 2.0 - 1.0, z, 1.0);
   for (uint k = 0u; k < 8u; k++)
      v[k] = vec4(float(layer + k), float(rx + 2u * k), float(ry + 3u * k), float(k * 11u + ((rx * ry) & 255u)));
}
