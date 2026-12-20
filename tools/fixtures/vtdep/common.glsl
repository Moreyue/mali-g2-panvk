layout(push_constant) uniform Pc { uint value; uint iters; uint magic; uint step; uvec2 addr; } pc;
/* Takes a while; the result is only known by running it. */
uint slow(uint seed)
{
   uint a = seed;
   for (uint i = 0u; i < pc.iters; i++)
      a = a * 1664525u + 1013904223u;
   return a == pc.magic ? 1u : 0u;
}
