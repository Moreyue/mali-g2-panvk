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

#elif defined(TCS_TRI) || defined(TCS_QUAD) || defined(TCS_ONE)
#if defined(TCS_TRI) /* reads what the other invocations wrote */
layout(vertices = 3) out;
#elif defined(TCS_QUAD) /* a level found by a number only known when it runs */
layout(vertices = 4) out;
#else /* fewer vertices out than in, and memory written */
layout(vertices = 1) out;
#endif
layout(location = 0) in vec4 v_color[];
layout(location = 1) flat in uint v_id[];
layout(location = 0) out vec4 c_color[];
layout(location = 1) flat out uint c_id[];
layout(location = 2) patch out vec4 c_patch;
layout(push_constant) uniform P { vec4 scale; } p;
layout(set = 0, binding = 0) uniform U { vec4 offset; } u;
layout(set = 0, binding = 1) buffer S { uint n; uint ids[]; } s;
in gl_PerVertex { vec4 gl_Position; float gl_PointSize; } gl_in[gl_MaxPatchVertices];
out gl_PerVertex { vec4 gl_Position; float gl_PointSize; } gl_out[];
void main()
{
#define i gl_InvocationID
   gl_out[i].gl_Position = gl_in[i].gl_Position + u.offset;
   gl_out[i].gl_PointSize = 1.0;
   c_color[i] = v_color[gl_PatchVerticesIn - 1 - i];
   c_id[i] = v_id[i] + gl_PrimitiveID;
   barrier();
#if defined(TCS_TRI)
   const vec4 next = gl_out[(i + 1) % 3].gl_Position;
   gl_TessLevelOuter[i] = 1.0 + 8.0 * distance(gl_out[i].gl_Position, next) * p.scale.x;
   if (i == 0) {
      gl_TessLevelInner[0] = 3.0;
      c_patch = c_color[1] + c_color[2];
   }
#elif defined(TCS_QUAD)
   gl_TessLevelOuter[i] = 2.0 + float(v_id[i] & 7u);
   gl_TessLevelInner[i & 1] = 5.5;
   if (i == 0)
      c_patch = vec4(gl_TessLevelOuter[c_id[0] & 3u]);
#else
   s.ids[atomicAdd(s.n, 1u) & 63u] = v_id[1];
   gl_TessLevelOuter = float[4](3.0, 7.0, 2.0, 2.0);
   gl_TessLevelInner = float[2](2.0, 2.0);
   c_patch = gl_in[1].gl_Position;
#endif
}

#elif defined(TES_TRI) || defined(TES_QUAD) || defined(TES_LINE) || defined(TES_POINT)
#if defined(TES_TRI)
layout(triangles, equal_spacing, ccw) in;
#elif defined(TES_QUAD)
layout(quads, fractional_odd_spacing, cw) in;
#elif defined(TES_LINE)
layout(isolines, fractional_even_spacing) in;
#else
layout(triangles, equal_spacing, point_mode) in;
#endif
layout(location = 0) in vec4 c_color[];
layout(location = 1) flat in uint c_id[];
layout(location = 2) patch in vec4 c_patch;
layout(location = 0) out vec4 g_color;
layout(location = 1) flat out uint g_id;
layout(push_constant) uniform P { vec4 scale; } p;
layout(set = 0, binding = 0) uniform U { vec4 offset; } u;
in gl_PerVertex { vec4 gl_Position; float gl_PointSize; } gl_in[gl_MaxPatchVertices];
out gl_PerVertex { vec4 gl_Position; float gl_PointSize; };
void main()
{
   const int last = gl_PatchVerticesIn - 1;
   gl_Position = mix(gl_in[0].gl_Position, gl_in[last].gl_Position, gl_TessCoord.x) + u.offset +
                 vec4(gl_TessCoord.yz, 0, 0) * p.scale;
   gl_PointSize = 1.0 + gl_TessLevelInner[0];
   g_color = c_color[last] * gl_TessCoord.y + c_patch;
   g_id = c_id[0] + gl_PrimitiveID;
}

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
