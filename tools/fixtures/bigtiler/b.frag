#version 450
layout(location = 0) flat in vec4 v[8];
layout(location = 0) out uint col;
void main() {
   uint c = 0x9E3779B9u;
   for (int k = 0; k < 8; k++)
      c = (c * 16777619u) ^ (uint(v[k].x) * 3u + uint(v[k].y) * 5u + uint(v[k].z) * 7u + uint(v[k].w));
   uvec2 p = uvec2(gl_FragCoord.xy);
   col = c ^ (p.y << 10) ^ p.x;
}
