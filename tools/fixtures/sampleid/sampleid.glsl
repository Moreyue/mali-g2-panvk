/* The stages of vulkan_sampleid.c. */
#version 450
#if defined(VS)
layout(location = 0) out vec2 pos;
layout(location = 1) out vec2 pos_s;
void main()
{
   const vec2 p = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 4.0 - 1.0;
   pos = pos_s = (p * 0.5 + 0.5) * 16.0; /* pixels */
   gl_Position = vec4(p, 0.5, 1.0);
   /* The second instance has a slanted edge through the image */
   if (gl_InstanceIndex == 1) {
      const vec2 q[3] = vec2[](vec2(-1.1, -1.1), vec2(1.3, -0.9), vec2(-0.8, 1.2));
      pos = pos_s = (q[gl_VertexIndex] * 0.5 + 0.5) * 16.0;
      gl_Position = vec4(q[gl_VertexIndex], 0.5, 1.0);
   }
}
#elif defined(FS)
layout(location = 0) in vec2 pos;
#if FS == 4
layout(location = 1) centroid in vec2 pos_s;
#elif FS == 1 || FS == 5
layout(location = 1) sample in vec2 pos_s;
#endif
layout(location = 0) out uvec4 o;
/* Sixteenths of a pixel */
uint sixteenth(vec2 v) { const uvec2 u = uvec2(round(fract(v) * 16.0)); return u.x | u.y << 8; }
void main()
{
#if FS == 0 /* who am I, and where */
   o = uvec4(gl_SampleID, gl_SampleMaskIn[0], sixteenth(gl_SamplePosition), sixteenth(gl_FragCoord.xy));
#elif FS == 1 /* the qualifier alone */
   o = uvec4(sixteenth(pos_s), 1, 2, 3);
#elif FS == 2 /* sampleShadingEnable alone, when the pipeline sets it */
   o = uvec4(gl_SampleMaskIn[0], sixteenth(pos), sixteenth(gl_FragCoord.xy), 0);
#elif FS == 4 /* centroid, at an edge */
   o = uvec4(sixteenth(pos_s), gl_SampleMaskIn[0], uvec2(floor(pos_s)));
#elif FS == 5 /* slopes of an input at the sample, at an edge: the neighbours may be helpers */
   o = uvec4(ivec4(round(vec4(dFdx(pos_s), dFdy(pos_s)) * 16.0)) + 100);
#else /* gl_SampleID in arithmetic and flow control */
   uint v = 7u;
   for (int i = 0; i < gl_SampleID; i++)
      v = v * 5u + uint(i);
   o = uvec4(v, gl_SampleID == 2 ? 1u : 0u, 0, 0);
#endif
}
#else /* CS */
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0) uniform usampler2DMS t;
layout(set = 0, binding = 1, std430) buffer B { uvec4 v[]; };
layout(push_constant) uniform P { uint samples; };
void main()
{
   for (uint s = 0; s < samples; s++)
      v[(gl_GlobalInvocationID.y * 16u + gl_GlobalInvocationID.x) * samples + s] =
         texelFetch(t, ivec2(gl_GlobalInvocationID.xy), int(s));
}
#endif
