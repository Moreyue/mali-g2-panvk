#version 450
#ifndef N
#define N 4
#endif
layout(location = 0) in vec4 v[N];
layout(location = 0) out vec4 c;
void main() {
   vec4 s = vec4(0.0);
   for (int i = 0; i < N; i++) s += v[i];
   c = s * (1.0 / float(N));
}
