layout(push_constant) uniform P { ivec4 rect; ivec2 size; uint seed; } p;
uint hash(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16); }
/* Flat, smooth or noise by blocks of 24 x 24 pixels, so that some of it compresses and some does not. */
uvec4 pattern(ivec2 at)
{
   ivec2 b = at / 24;
   uint k = hash(p.seed + uint(b.x) * 131u + uint(b.y) * 7919u);
   if (k % 3u == 0u) return uvec4(k >> 8, k >> 12, k >> 16, k >> 4) & 255u;
   if (k % 3u == 1u) return uvec4(at.x * 3, at.y * 5, at.x + at.y, k >> 8) & 255u;
   uint n = hash(k + uint(at.x) + uint(at.y) * 4099u);
   return uvec4(n, n >> 8, n >> 16, n >> 24) & 255u;
}
bool stored(ivec2 at) { return (at.x / 5 + at.y / 7) % 3 == 0; }
