#version 460
// Quad swaps, quad broadcasts and shuffle_xor by 0 to 3 against the value the neighbour pixel has by definition.
// Every wrong component adds one to the output: an all-zero image is a pass.
#extension GL_KHR_shader_subgroup_quad : require
#extension GL_KHR_shader_subgroup_shuffle : require
#extension GL_KHR_shader_subgroup_vote : require
layout(location = 0) out vec4 o;

uint h(uvec2 p) { uint x = p.x * 73856093u ^ p.y * 19349663u; x ^= x >> 13; return x * 1274126177u; }
uvec4 v4(uvec2 p) { return uvec4(h(p), h(p + 7u), h(p * 3u), p.x | (p.y << 16)); }
float e(bvec4 ok) { return dot(vec4(not(ok)), vec4(1.0)); }

void main() {
  uvec2 p = uvec2(gl_FragCoord.xy), q = p & ~1u;
  uvec4 me = v4(p);
  bool b = (h(p) & 1u) != 0u;
  vec4 bad = vec4(0.0);

  bad.x += e(equal(subgroupQuadSwapHorizontal(me), v4(p ^ uvec2(1, 0))));
  bad.x += e(equal(subgroupQuadSwapVertical(me), v4(p ^ uvec2(0, 1))));
  bad.x += e(equal(subgroupQuadSwapDiagonal(me), v4(p ^ uvec2(1, 1))));
  bad.y += e(equal(subgroupShuffleXor(me, 0u), me));
  bad.y += e(equal(subgroupShuffleXor(me, 1u), v4(p ^ uvec2(1, 0))));
  bad.y += e(equal(subgroupShuffleXor(me, 2u), v4(p ^ uvec2(0, 1))));
  bad.y += e(equal(subgroupShuffleXor(me, 3u), v4(p ^ uvec2(1, 1))));
  bad.z += e(equal(subgroupQuadBroadcast(me, 0u), v4(q)));
  bad.z += e(equal(subgroupQuadBroadcast(me, 1u), v4(q + uvec2(1, 0))));
  bad.z += e(equal(subgroupQuadBroadcast(me, 2u), v4(q + uvec2(0, 1))));
  bad.z += e(equal(subgroupQuadBroadcast(me, 3u), v4(q + uvec2(1, 1))));
  bad.w += float(subgroupQuadSwapHorizontal(b) != ((h(p ^ uvec2(1, 0)) & 1u) != 0u));
  bad.w += float(subgroupShuffleXor(b, 2u) != ((h(p ^ uvec2(0, 1)) & 1u) != 0u));
  // Under control flow the whole quad takes
  if ((h(q) & 2u) != 0u)
    bad.w += e(equal(subgroupShuffleXor(me.wzyx, 1u), v4(p ^ uvec2(1, 0)).wzyx));
  // Wider shuffles still go through the loop; twice is the identity
  if (subgroupAll(true))
    bad.w += e(equal(subgroupShuffleXor(subgroupShuffleXor(me, 4u), 4u), me));
  o = bad;
}
