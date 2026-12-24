/* The stages of vulkan_gstess.c, one per define. Every patch or primitive has a cell of a 4x4 grid, every instance a
 * quarter of that. */
#version 460
#extension GL_ARB_shader_draw_parameters : require
layout(push_constant) uniform P { int k, mode; float size; } p;

#if defined(VS)
layout(location = 0) in vec4 color;
layout(location = 1) in vec4 tint; /* once per instance */
layout(location = 0) out vec4 o_color;
layout(location = 1) flat out uint o_id;
out gl_PerVertex { vec4 gl_Position; float gl_PointSize; };
void main()
{
   const int v = gl_VertexIndex, i = gl_InstanceIndex, cell = v / p.k, c = v % p.k;
   vec2 pos;
   if (p.mode == 0) { /* lists: triangles, quads, points, or five vertices along a diagonal */
      const vec2 corner = p.k == 1 ? vec2(0.5) : p.k == 5 ? vec2(c) / 4.0 : vec2(c & 1, c >> 1);
      pos = vec2(cell & 3, cell >> 2 & 3) * 0.5 - 0.98 + vec2(i & 1, i >> 1 & 1) * 0.25 + corner * 0.2;
      o_id = cell;
   } else if (p.mode == 1) { /* strips */
      pos = vec2(v * 0.11 - 0.95, (v & 1) * 0.35 - 0.95 + i * 0.45);
      o_id = v;
   } else { /* fans */
      pos = v == 0 ? vec2(0) : vec2(cos(v * 0.4), sin(v * 0.4)) * (0.9 - i * 0.2);
      o_id = v;
   }
   gl_Position = vec4(pos, 0.5, 1.0);
   gl_PointSize = 1.0;
   o_color = color * tint + vec4(0, gl_DrawIDARB * 0.1, 0, 0);
}

#elif defined(FS)
layout(location = 0) in vec4 g_color;
layout(location = 1) flat in uint g_id;
layout(location = 0) out vec4 o;
void main() { o = vec4(g_color.rg, float((gl_PrimitiveID & 15) * 8 + (g_id & 7u) * 16u) / 255.0, 1.0); }

#elif defined(TCS_TRI) || defined(TCS_QUAD) || defined(TCS_LINE)
#if defined(TCS_TRI)
#define N 3
#elif defined(TCS_QUAD)
#define N 4
#else
#define N 2 /* fewer than come in */
#endif
layout(vertices = N) out;
layout(location = 0) in vec4 v_color[];
layout(location = 1) flat in uint v_id[];
layout(location = 0) out vec4 c_color[];
layout(location = 1) flat out uint c_id[];
layout(location = 2) patch out vec4 c_patch;
in gl_PerVertex { vec4 gl_Position; float gl_PointSize; } gl_in[gl_MaxPatchVertices];
out gl_PerVertex { vec4 gl_Position; float gl_PointSize; } gl_out[];
#define i gl_InvocationID
void main()
{
   const int from = N == 2 ? i * (gl_PatchVerticesIn - 1) : i;
   gl_out[i].gl_Position = gl_in[from].gl_Position;
   gl_out[i].gl_PointSize = 1.0;
   c_color[i] = v_color[from];
   c_id[i] = v_id[from];
   barrier();
   /* Each invocation sets one level, from what its neighbour wrote. */
   const float level = 1.0 + float((c_id[(i + 1) % N] + uint(i) * 3u) % 7u) + p.size;
   if (N == 2) {
      gl_TessLevelOuter[i] = i == 0 ? 3.0 : level;
   } else {
      gl_TessLevelOuter[i] = level;
   }
   if (i == 0) {
      gl_TessLevelInner[0] = 1.0 + float(gl_PrimitiveID % 5) + p.size;
      gl_TessLevelInner[1] = 4.0 + p.size;
      c_patch = vec4(0.1 * c_color[1].r, 0.02 * gl_PatchVerticesIn, 0, 0);
   }
}

#elif defined(TES_TRI) || defined(TES_QUAD) || defined(TES_LINE) || defined(TES_TPT) || defined(TES_QPT)
#if defined(TES_TRI)
layout(triangles, equal_spacing, ccw) in;
#elif defined(TES_QUAD)
layout(quads, fractional_odd_spacing, cw) in;
#elif defined(TES_LINE)
layout(isolines, equal_spacing) in;
#elif defined(TES_TPT)
layout(triangles, fractional_even_spacing, point_mode) in;
#else
layout(quads, equal_spacing, point_mode) in;
#endif
layout(location = 0) in vec4 c_color[];
layout(location = 1) flat in uint c_id[];
layout(location = 2) patch in vec4 c_patch;
layout(location = 0) out vec4 o_color;
layout(location = 1) flat out uint o_id;
in gl_PerVertex { vec4 gl_Position; float gl_PointSize; } gl_in[gl_MaxPatchVertices];
out gl_PerVertex { vec4 gl_Position; float gl_PointSize; };
#define MIX(a) (weight[0] * a[0] + weight[1] * a[1] + weight[2] * a[2] + weight[3] * a[3])
void main()
{
   const vec3 t = gl_TessCoord;
#if defined(TES_TRI) || defined(TES_TPT)
   gl_Position = t.x * gl_in[0].gl_Position + t.y * gl_in[1].gl_Position + t.z * gl_in[2].gl_Position;
   o_color = t.x * c_color[0] + t.y * c_color[1] + t.z * c_color[2];
#elif defined(TES_LINE)
   gl_Position = mix(gl_in[0].gl_Position, gl_in[1].gl_Position, t.x) + vec4(0.08 * t.y, 0, 0, 0);
   o_color = mix(c_color[0], c_color[1], t.x);
#else
   gl_Position = mix(mix(gl_in[0].gl_Position, gl_in[1].gl_Position, t.x),
                     mix(gl_in[2].gl_Position, gl_in[3].gl_Position, t.x), t.y);
   o_color = mix(mix(c_color[0], c_color[1], t.x), mix(c_color[2], c_color[3], t.x), t.y);
#endif
   gl_PointSize = 1.0;
   o_color += c_patch + vec4(gl_TessLevelInner[0] * 0.02, gl_TessLevelOuter[1] * 0.02, 0, 0);
   o_id = c_id[0] + uint(gl_PrimitiveID);
}

#else /* GS_* */
#if defined(GS_STRIP) /* points to quads that face the front */
layout(points) in;
layout(triangle_strip, max_vertices = 4) out;
#elif defined(GS_DYNAMIC) /* how much comes out depends on the data */
layout(triangles, invocations = 2) in;
layout(triangle_strip, max_vertices = 12) out;
#elif defined(GS_STORE) /* triangles in and out, and memory written */
layout(triangles) in;
layout(triangle_strip, max_vertices = 3) out;
#elif defined(GS_ADJ) /* lines with adjacency to short lines */
layout(lines_adjacency) in;
layout(line_strip, max_vertices = 4) out;
#endif
layout(location = 0) in vec4 v_color[];
layout(location = 1) flat in uint v_id[];
layout(location = 0) out vec4 g_color;
layout(location = 1) flat out uint g_id;
layout(set = 0, binding = 0) buffer S { uint n, sum; } s;
in gl_PerVertex { vec4 gl_Position; float gl_PointSize; } gl_in[];
out gl_PerVertex { vec4 gl_Position; float gl_PointSize; };
/* Drivers turn the odd triangles of a strip differently (the vendor's i + 1, i, i + 2; the
 * specification's i, i + 2, i + 1), so triangles are known by their lowest vertex. */
uint ident(int i)
{
#if defined(GS_DYNAMIC) || defined(GS_STORE)
   return min(v_id[0], min(v_id[1], v_id[2]));
#else
   return v_id[i];
#endif
}
void vertex(int i, vec2 d)
{
   gl_Position = gl_in[i].gl_Position + vec4(d, 0, 0);
   gl_PointSize = 1.0;
   g_color = v_color[i];
   g_id = ident(i);
   gl_PrimitiveID = gl_PrimitiveIDIn;
   EmitVertex();
}
void main()
{
#if defined(GS_STRIP)
   for (int i = 0; i < 4; i++)
      vertex(0, vec2(i & 1, i >> 1) * 0.02);
#elif defined(GS_DYNAMIC)
   for (uint q = 0; q < (ident(0) & 3u); q++) {
      for (int i = 0; i < 3; i++)
         vertex(i, vec2(float(q) * 0.02, float(gl_InvocationID) * 0.03));
      EndPrimitive();
   }
#elif defined(GS_STORE)
   atomicAdd(s.n, 1u);
   atomicAdd(s.sum, ident(0) * 3u + uint(gl_PrimitiveIDIn));
   for (int i = 0; i < 3; i++)
      vertex(i, vec2(0));
#elif defined(GS_ADJ)
   vertex(1, vec2(0));
   vertex(2, vec2(0));
   EndPrimitive();
   vertex(0, vec2(0, 0.1));
   vertex(3, vec2(0, 0.1));
#endif
}
#endif
