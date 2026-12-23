#version 450
#extension GL_ARB_shader_viewport_layer_array : require
// The hash the CPU model has to match. READ_LV: also mixes in gl_Layer and gl_ViewportIndex.
layout(location = 0) flat in uvec2 tag;
layout(location = 0) out uint color;
uint mix1(uint h, uint v) { return (h ^ v) * 0x01000193u; }
void main()
{
   uint h = mix1(mix1(mix1(mix1(0x811c9dc5u, tag.x), tag.y), uint(gl_FragCoord.x)), uint(gl_FragCoord.y));
#ifdef READ_LV
   h = mix1(mix1(h, uint(gl_Layer)), uint(gl_ViewportIndex) + 7u);
#endif
   color = h | 1u;
}
