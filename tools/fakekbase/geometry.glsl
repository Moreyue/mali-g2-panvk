/* The stages of geometry.c, one per define. */
#version 460
#extension GL_ARB_shader_draw_parameters : require

#if defined(VS)
layout(location = 0) in vec4 pos;
layout(location = 1) in vec4 color; /* once per instance */
layout(location = 0) out vec4 v_color;
layout(location = 1) flat out uint v_id;
layout(push_constant) uniform P { vec4 scale; } p;
out gl_PerVertex { vec4 gl_Position; float gl_PointSize; };
void main()
{
   gl_Position = pos * p.scale + float(gl_BaseVertexARB + gl_DrawIDARB) * 1e-6;
   gl_PointSize = 1.0;
   v_color = color;
   v_id = gl_VertexIndex + gl_InstanceIndex + gl_BaseInstanceARB;
}

#elif defined(FS)
layout(location = 0) in vec4 g_color;
layout(location = 1) flat in uint g_id;
layout(location = 0) out vec4 o;
void main() { o = g_color + float(g_id + gl_PrimitiveID) * 1e-6; }

#else /* GS_* */
#if defined(GS_STRIP) /* points to quads: a fixed strip */
layout(points) in;
layout(triangle_strip, max_vertices = 4) out;
#elif defined(GS_DYNAMIC) /* how much comes out depends on the data */
layout(triangles, invocations = 2) in;
layout(triangle_strip, max_vertices = 12) out;
#elif defined(GS_STORE) /* triangles in and out, and memory written */
layout(triangles) in;
layout(triangle_strip, max_vertices = 3) out;
#elif defined(GS_ADJ) /* lines with adjacency to points */
layout(lines_adjacency) in;
layout(points, max_vertices = 2) out;
#endif
layout(location = 0) in vec4 v_color[];
layout(location = 1) flat in uint v_id[];
layout(location = 0) out vec4 g_color;
layout(location = 1) flat out uint g_id;
layout(push_constant) uniform P { vec4 scale; } p;
layout(set = 0, binding = 0) uniform U { vec4 offset; } u;
layout(set = 0, binding = 1) buffer S { uint n; uint ids[]; } s;
in gl_PerVertex { vec4 gl_Position; float gl_PointSize; } gl_in[];
out gl_PerVertex { vec4 gl_Position; float gl_PointSize; };

void vertex(int i, vec2 d)
{
   gl_Position = gl_in[i].gl_Position + vec4(d, 0, 0) * p.scale + u.offset;
   gl_PointSize = 2.0;
   g_color = v_color[i];
   g_id = v_id[i];
   gl_PrimitiveID = gl_PrimitiveIDIn;
   EmitVertex();
}
void main()
{
#if defined(GS_STRIP)
   for (int i = 0; i < 4; i++)
      vertex(0, vec2(i & 1, i >> 1) * 0.1);
#elif defined(GS_DYNAMIC)
   for (uint q = 0; q < (v_id[0] & 3u); q++) {
      for (int i = 0; i < 3; i++)
         vertex(i, vec2(float(q) * 0.1, gl_InvocationID));
      EndPrimitive();
   }
#elif defined(GS_STORE)
   s.ids[atomicAdd(s.n, 1u) & 63u] = v_id[0];
   for (int i = 0; i < 3; i++) {
      gl_Layer = gl_PrimitiveIDIn & 1;
      vertex(i, vec2(0));
   }
#elif defined(GS_ADJ)
   vertex(1, vec2(0));
   EndPrimitive();
   vertex(2, vec2(0));
#endif
}
#endif
