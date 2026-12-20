#version 460
// dFdx/dFdy against the difference of the two neighbour pixels' values by definition. The values are small integers, so
// the differences are exact in 32 and in 16 bits. Every wrong component adds one: an all-zero image is a pass.
layout(location = 0) out vec4 o;

uint h(uvec2 p) { uint x = p.x * 73856093u ^ p.y * 19349663u; x ^= x >> 13; return x * 1274126177u; }
vec4 v4(uvec2 p) { uint a = h(p); return vec4(a & 255u, (a >> 8) & 255u, (a >> 16) & 255u, a >> 24); }
float e(bvec4 ok) { return dot(vec4(not(ok)), vec4(1.0)); }
bvec4 either(vec4 d, vec4 a, vec4 b) { return bvec4(uvec4(equal(d, a)) | uvec4(equal(d, b))); }

void main() {
  uvec2 p = uvec2(gl_FragCoord.xy), q = p & ~1u;
  vec4 me = v4(p), bad = vec4(0.0);
  vec4 x0 = v4(q + uvec2(1, 0)) - v4(q), x1 = v4(q + uvec2(1, 1)) - v4(q + uvec2(0, 1));
  vec4 y0 = v4(q + uvec2(0, 1)) - v4(q), y1 = v4(q + uvec2(1, 1)) - v4(q + uvec2(1, 0));
  vec4 fx = (p.y & 1u) == 0u ? x0 : x1, fy = (p.x & 1u) == 0u ? y0 : y1;

  bad.x += e(equal(dFdxFine(me), fx)) + e(equal(dFdyFine(me), fy));
  bad.y += e(either(dFdx(me), x0, x1)) + e(either(dFdy(me), y0, y1));
  bad.y += e(either(dFdxCoarse(me), x0, x1)) + e(either(dFdyCoarse(me), y0, y1));
  bad.z += e(equal(abs(dFdxFine(me)), abs(fx))) + e(equal(abs(dFdyFine(me)), abs(fy)));
  mediump vec4 m = me;
  mediump vec4 mx = dFdxFine(m), my = dFdyFine(m), w = fwidthFine(m);
  bad.w += e(equal(vec4(mx), fx)) + e(equal(vec4(my), fy)) + e(equal(vec4(w), abs(fx) + abs(fy)));
  o = bad;
}
