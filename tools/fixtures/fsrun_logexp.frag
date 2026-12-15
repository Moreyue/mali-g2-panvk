#version 450
// vulkan_fsrun check for log2 / exp2 / pow (PAN_G2_ISEL bit 19: FLOG.f32 / FEXPF.f32 on v15).
// Target 0 is RGBA32F: (log2(x), exp2(y), pow(x, z), x). Column 0-3 carry special inputs:
// x = 0, x = -1, y = 200, y = -200, and column 4 x = +inf. tools/fixtures/fsrun_logexp.py checks it.
layout(location = 0) out vec4 o;
void main()
{
   vec2 p = gl_FragCoord.xy;
   float x = p.x * p.x * 0.0731 + p.y * 0.137 + 0.001;
   float y = (p.x - 32.0) * 0.173 + p.y * 0.011;
   float z = (p.y - 16.0) * 0.061;
   int c = int(p.x);
   if (c == 0) x = 0.0;
   if (c == 1) x = -1.0;
   if (c == 2) y = 200.0;
   if (c == 3) y = -200.0;
   if (c == 4) x = 1.0 / 0.0;
   o = vec4(log2(x), exp2(y), pow(x, z), x);
}
