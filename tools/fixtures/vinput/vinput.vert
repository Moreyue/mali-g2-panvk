#version 450
// One pixel per vertex and instance; the colour is a hash of everything the shader reads.
// ATTRS: list of X(location); WORDS: list of W(push constant word); UBO: a push descriptor; DYN: a buffer with a dynamic offset.
layout(push_constant) uniform P { uint base; uint w[31]; } p;
#ifdef UBO
layout(set = 0, binding = 0) uniform U { uvec4 u; };
#endif
#ifdef DYN
layout(set = 1, binding = 0) uniform D { uvec4 d; };
#endif
#define X(l) layout(location = l) in uvec4 a##l;
ATTRS
#undef X
layout(location = 0) flat out uint value;
void main()
{
   uint h = 0x811c9dc5u;
#define X(l) h = (h ^ (a##l.x + a##l.w * 0x9e3779b1u + uint(l))) * 0x01000193u;
   ATTRS
#undef X
#define W(i) h = (h ^ p.w[i]) * 0x01000193u;
   WORDS
#ifdef UBO
   h = (h ^ u.x ^ u.w) * 0x01000193u;
#endif
#ifdef DYN
   h = (h ^ d.y) * 0x01000193u;
#endif
   value = h | 1u;
   uint at = p.base + uint(gl_InstanceIndex) * 8u + uint(gl_VertexIndex);
   gl_Position = vec4((vec2(at & 511u, at >> 9) + 0.5) / 256.0 - 1.0, 0.0, 1.0);
   gl_PointSize = 1.0;
}
