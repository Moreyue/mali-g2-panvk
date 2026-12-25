#version 450
// Compile with glslangValidator -V to preserve the layout reflected by FSRUN_VS_SHARED.
layout(set = 0, binding = 0, std140) uniform Data { vec4 entries[784]; } src;
layout(set = 0, binding = 1, std140) uniform Index { uint index; } params;
layout(location = 0) flat in vec4 value;
layout(location = 0) out vec4 color;

void main()
{
   color = value;
}
