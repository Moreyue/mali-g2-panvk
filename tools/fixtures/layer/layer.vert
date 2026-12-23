#version 450
#extension GL_ARB_shader_viewport_layer_array : require
// A full-target triangle or a rectangle; instance i goes to layer (i * mul + add) % layers.
// SET_LAYER: write gl_Layer; SET_VPI: write gl_ViewportIndex = 0.
layout(push_constant) uniform P { uint id, mul, add, layers, flags, vbase; float x0, y0, x1, y1; } p;
layout(location = 0) flat out uvec2 tag;
const uint quad[6] = uint[](0, 1, 2, 2, 1, 3);
void main()
{
   uint vi = uint(gl_VertexIndex), inst = uint(gl_InstanceIndex);
   uint c = (p.flags & 1u) != 0u ? vi - p.vbase : (p.flags & 2u) != 0u ? quad[vi] : vi;
   vec2 pos = (p.flags & 2u) != 0u ? vec2((c & 1u) != 0u ? p.x1 : p.x0, (c & 2u) != 0u ? p.y1 : p.y0)
                                   : vec2(c == 1u ? 3.0 : -1.0, c == 2u ? 3.0 : -1.0);
   gl_Position = vec4(pos, 0.0, 1.0);
#ifdef SET_LAYER
   gl_Layer = int((inst * p.mul + p.add) % p.layers);
#endif
#ifdef SET_VPI
   gl_ViewportIndex = 0;
#endif
   tag = uvec2(p.id, inst);
}
