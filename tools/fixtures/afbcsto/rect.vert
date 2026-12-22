#version 450
layout(push_constant) uniform P { ivec4 rect; ivec2 size; uint seed; } p;
void main()
{
   vec2 c = vec2((gl_VertexIndex & 1) != 0 ? p.rect.z : p.rect.x, (gl_VertexIndex & 2) != 0 ? p.rect.w : p.rect.y);
   gl_Position = vec4(c / vec2(p.size) * 2.0 - 1.0, 0.0, 1.0);
}
