#version 450
// Pass A: instance = one cell of a 16x16 grid over a w x w image, two triangles, constant depth 0.5.
layout(push_constant) uniform Params { uint w; uint loops; uint zero; uint layers; } pc;
layout(location = 0) flat out uint cell;
const vec2 corner[6] = vec2[6](vec2(0, 0), vec2(1, 0), vec2(0, 1), vec2(1, 0), vec2(1, 1), vec2(0, 1));
void main() {
   uint i = uint(gl_InstanceIndex);
   float cs = float(pc.w / 16u);
   vec2 px = (vec2(float(i & 15u), float(i >> 4)) + corner[gl_VertexIndex]) * cs;
   cell = i;
   gl_Position = vec4(px / float(pc.w) * 2.0 - 1.0, 0.5, 1.0);
}
