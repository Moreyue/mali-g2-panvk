#version 450
layout(set = 0, binding = 0, std140) uniform Data { vec4 entries[784]; } src;
layout(set = 0, binding = 1, std140) uniform Index { uint index; } params;
layout(location = 0) flat out vec4 value;

void main()
{
   uint base = params.index * 49u + 38u;
   value = src.entries[base] + 2.0 * src.entries[base + 1u] +
           4.0 * src.entries[base + 2u] + 8.0 * src.entries[base + 3u];

   // The first triangle fills the target. Extra triangles are outside the viewport.
   vec2 p = vec2(gl_VertexIndex == 0 || gl_VertexIndex == 2 ? -1.0 : 3.0,
                 gl_VertexIndex == 0 || gl_VertexIndex == 1 ? -1.0 : 3.0);
   float scale = 1.0 + clamp(dot(value, vec4(1.0 / 65536.0)), 0.0, 0.5);
   gl_Position = vec4(p * scale, 0.0, 1.0);
}
