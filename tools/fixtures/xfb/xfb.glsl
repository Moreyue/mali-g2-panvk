/* The stages of vulkan_xfb.c, one per define. Everything captured says which vertex, instance, primitive and draw it
 * came from, in values that are exact. */
#version 460
#extension GL_ARB_shader_draw_parameters : require

#if defined(VSX) || defined(GS_STATIC) || defined(GS_DYNAMIC) || defined(GS_LINES) || defined(TES)
/* 32 and 20 bytes, with holes in both */
layout(location = 0, xfb_buffer = 0, xfb_stride = 32, xfb_offset = 0) flat out uvec4 o_id;
layout(location = 1, xfb_buffer = 0, xfb_stride = 32, xfb_offset = 20) out vec2 o_two;
layout(location = 2, xfb_buffer = 1, xfb_stride = 20, xfb_offset = 4) out float o_arr[3];
#endif

#if defined(VSX)
layout(location = 0) in uvec4 a;
layout(location = 1) in uvec4 t; /* once per instance */
layout(xfb_buffer = 2, xfb_stride = 28) out gl_PerVertex {
   layout(xfb_offset = 4) vec4 gl_Position;
#if VSX == 1
   layout(xfb_offset = 20) float gl_ClipDistance[2];
#endif
   float gl_PointSize;
};
#if VSX == 0
layout(location = 5, xfb_buffer = 2, xfb_offset = 20) out float o_clip[2];
#else
#define o_clip gl_ClipDistance
#endif
void main()
{
   const int v = gl_VertexIndex;
   o_id = uvec4(v, gl_InstanceIndex, a.x * 256u + t.x, gl_DrawIDARB);
   o_two = vec2(a.y, t.y);
   for (int i = 0; i < 3; i++)
      o_arr[i] = float(v * 4 + i);
   gl_Position = vec4(float(v & 7) * 0.25 - 1.0, float(v >> 3 & 7) * 0.25 - 1.0, 0.5, 1.0);
   o_clip[0] = float(v);
   o_clip[1] = float(gl_InstanceIndex + 1);
   gl_PointSize = 1.0;
}

#elif defined(VS)
layout(location = 0) in uvec4 a;
layout(location = 1) in uvec4 t;
layout(location = 0) flat out uvec4 v_id;
out gl_PerVertex { vec4 gl_Position; float gl_PointSize; };
void main()
{
   const int v = gl_VertexIndex;
   v_id = uvec4(v, gl_InstanceIndex, a.x * 256u + t.x, gl_DrawIDARB);
   gl_Position = vec4(float(v & 7) * 0.25 - 1.0, float(v >> 3 & 7) * 0.25 - 1.0, 0.5, 1.0);
   gl_PointSize = 1.0;
}

#elif defined(FS)
layout(location = 0) out vec4 o;
void main() { o = vec4(1); }

#elif defined(TCS)
layout(vertices = 4) out;
layout(location = 0) flat in uvec4 v_id[];
layout(location = 0) flat out uvec4 c_id[];
in gl_PerVertex { vec4 gl_Position; float gl_PointSize; } gl_in[gl_MaxPatchVertices];
out gl_PerVertex { vec4 gl_Position; float gl_PointSize; } gl_out[];
void main()
{
   gl_out[gl_InvocationID].gl_Position = gl_in[gl_InvocationID].gl_Position;
   gl_out[gl_InvocationID].gl_PointSize = 1.0;
   c_id[gl_InvocationID] = v_id[gl_InvocationID];
   if (gl_InvocationID == 0) {
      gl_TessLevelOuter[0] = gl_TessLevelOuter[2] = float(1 << (gl_PrimitiveID & 1));
      gl_TessLevelOuter[1] = gl_TessLevelOuter[3] = 2.0;
      gl_TessLevelInner[0] = gl_TessLevelInner[1] = 2.0;
   }
}

#elif defined(TES)
#if TES == 0
layout(quads, equal_spacing, ccw) in;
#elif TES == 1
layout(quads, equal_spacing, cw) in;
#elif TES == 2
layout(isolines, equal_spacing) in;
#else
layout(quads, equal_spacing, point_mode) in;
#endif
layout(location = 0) flat in uvec4 c_id[];
in gl_PerVertex { vec4 gl_Position; float gl_PointSize; } gl_in[gl_MaxPatchVertices];
out gl_PerVertex { vec4 gl_Position; float gl_PointSize; };
void main()
{
   o_id = uvec4(c_id[0].x, c_id[0].y, gl_PrimitiveID, c_id[0].w);
   o_two = gl_TessCoord.xy;
   for (int i = 0; i < 3; i++)
      o_arr[i] = float(c_id[i].x);
   gl_Position = mix(mix(gl_in[0].gl_Position, gl_in[1].gl_Position, gl_TessCoord.x),
                     mix(gl_in[2].gl_Position, gl_in[3].gl_Position, gl_TessCoord.x), gl_TessCoord.y);
   gl_PointSize = 1.0;
}

#elif defined(TESG) /* the one in front of a geometry shader */
layout(quads, equal_spacing, ccw) in;
layout(location = 0) flat in uvec4 c_id[];
layout(location = 0) flat out uvec4 v_id;
in gl_PerVertex { vec4 gl_Position; float gl_PointSize; } gl_in[gl_MaxPatchVertices];
out gl_PerVertex { vec4 gl_Position; float gl_PointSize; };
void main()
{
   v_id = uvec4(c_id[0].x + uint(gl_TessCoord.x * 8.0) + uint(gl_TessCoord.y * 64.0), c_id[0].yzw);
   gl_Position = gl_in[0].gl_Position + vec4(gl_TessCoord.xy * 0.2, 0, 0);
   gl_PointSize = 1.0;
}

#else /* GS_* */
#if defined(GS_STATIC) /* a quad for every point: a strip of two */
layout(points) in;
layout(triangle_strip, max_vertices = 4) out;
#elif defined(GS_DYNAMIC) /* strips as long as the data says, some of them too short */
layout(triangles, invocations = 2) in;
layout(triangle_strip, max_vertices = 12) out;
#elif defined(GS_LINES)
layout(lines_adjacency) in;
layout(line_strip, max_vertices = 6) out;
#else /* GS_STREAMS */
layout(points) in;
layout(points, max_vertices = 16) out;
layout(stream = 0, location = 0, xfb_buffer = 0, xfb_stride = 32, xfb_offset = 0) flat out uvec4 s0;
layout(stream = 1, location = 1, xfb_buffer = 1, xfb_stride = 20, xfb_offset = 4) flat out uvec2 s1;
layout(stream = 2, location = 2, xfb_buffer = 2, xfb_stride = 28, xfb_offset = 0) flat out uvec3 s2;
layout(stream = 3, location = 3, xfb_buffer = 3, xfb_stride = 8, xfb_offset = 0) flat out uint s3;
#endif
layout(location = 0) flat in uvec4 v_id[];
in gl_PerVertex { vec4 gl_Position; float gl_PointSize; } gl_in[];
out gl_PerVertex { vec4 gl_Position; float gl_PointSize; };
#if !defined(GS_STREAMS)
void vertex(int i, int n)
{
   o_id = uvec4(v_id[i].x, v_id[i].y, uint(gl_PrimitiveIDIn), uint(n * 256 + gl_InvocationID * 16) + v_id[i].w);
   o_two = vec2(n, i);
   for (int j = 0; j < 3; j++)
      o_arr[j] = float(n * 4 + j);
   gl_Position = gl_in[i].gl_Position + vec4(float(n & 1) * 0.1, float(n >> 1) * 0.1, 0, 0);
   gl_PointSize = 1.0;
   EmitVertex();
}
#endif
void main()
{
#if defined(GS_STATIC)
   for (int i = 0; i < 4; i++)
      vertex(0, i);
#elif defined(GS_DYNAMIC)
   const int n = int((v_id[0].x + v_id[1].x + v_id[2].x + uint(gl_InvocationID)) % 7u);
   for (int i = 0; i < n; i++)
      vertex(i % 3, i);
   EndPrimitive();
   for (int i = 0; i < 3 + (n & 1); i++)
      vertex(2 - i % 3, 8 + i);
#elif defined(GS_LINES)
   for (int i = 0; i < 4; i++)
      vertex(i, i);
   EndPrimitive();
   vertex(1, 4);
   vertex(2, 5);
#else
   const uint n = v_id[0].x;
   gl_PointSize = 1.0;
   for (uint i = 0; i < 1u + n % 3u; i++) {
      gl_Position = gl_in[0].gl_Position;
      s0 = uvec4(v_id[0].xy, i, v_id[0].w);
      EmitStreamVertex(0);
      if ((n & 1u) != 0u) {
         s1 = uvec2(n, i);
         EmitStreamVertex(1);
      }
      s2 = uvec3(n, i, 2);
      EmitStreamVertex(2);
      if (i == 1u) {
         s3 = n;
         EmitStreamVertex(3);
      }
   }
#endif
}
#endif
