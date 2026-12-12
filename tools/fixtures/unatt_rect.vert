#version 450
// Axis-aligned rectangle (two triangles) in pixel coordinates at constant clip depth pc.z.
layout(push_constant) uniform Params { uint k; float w; float h; float z; vec4 rect; uint gradient; } pc;
const vec2 corner[6] = vec2[6](vec2(0, 0), vec2(1, 0), vec2(0, 1), vec2(1, 0), vec2(1, 1), vec2(0, 1));
void main() {
   vec2 px = mix(pc.rect.xy, pc.rect.zw, corner[gl_VertexIndex]);
   gl_Position = vec4(px / vec2(pc.w, pc.h) * 2.0 - 1.0, pc.z, 1.0);
}
