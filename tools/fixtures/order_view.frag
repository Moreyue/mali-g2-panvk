#version 450
#extension GL_EXT_multiview : require
layout(location=0) flat in uint view;
layout(location=0) out uvec2 o;
void main() { o = uvec2(view, gl_ViewIndex); }
