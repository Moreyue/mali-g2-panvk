#version 450
#ifdef VB
layout(location = 0) in uint a; /* 1, or nothing is drawn */
#endif
void main() {
   gl_Position = vec4(vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2) * 2.0 - 1.0, 0.0, 1.0);
#ifdef VB
   if (a != 1u)
      gl_Position = vec4(-9.0, -9.0, 0.0, 1.0);
#endif
}
