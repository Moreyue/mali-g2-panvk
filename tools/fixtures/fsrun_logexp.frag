#version 450
// vulkan_fsrun check for log2 / exp2 / pow / sqrt (PAN_G2_ISEL bit 19: FLOG.f32, FEXPF.f32 and
// FSQRT.f32 on v15). Target 0 is RGBA32F: (log2(x), exp2(y), pow(x, z), sqrt(x)); the inputs are
// exact in float. Columns 0-4 carry special inputs: x = 0, x = -1, y = 200, y = -200, x = +inf.
// tools/fixtures/fsrun_logexp.py checks the dump.
layout(location = 0) out vec4 o;
void main()
{
   int i = int(gl_FragCoord.x), j = int(gl_FragCoord.y);
   float x = float(i + j * 64 + 1) * 0.03125;
   float y = float(i - 32) * 0.25 + float(j) * 0.0078125;
   float z = float(j - 16) * 0.0625;
   if (i == 0) x = 0.0;
   if (i == 1) x = -1.0;
   if (i == 2) y = 200.0;
   if (i == 3) y = -200.0;
   if (i == 4) x = 1.0 / 0.0;
   o = vec4(log2(x), exp2(y), pow(x, z), sqrt(x));
}
