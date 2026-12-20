#version 450
#extension GL_EXT_multiview : require
layout(location=0) flat out uint view;
layout(push_constant) uniform P { uint salt; } pc;
/* instance 0 covers the left half, instance 1 the right half */
void main() {
 vec2 p = vec2((gl_VertexIndex & 1) * 2 - 1, (gl_VertexIndex >> 1) * 2 - 1);
 p.x = p.x * 0.5 + (gl_InstanceIndex == 0 ? -0.5 : 0.5);
 gl_Position = vec4(p, 0, 1);
 view = 1u + gl_ViewIndex * 16u + gl_InstanceIndex * 64u + pc.salt;
}
