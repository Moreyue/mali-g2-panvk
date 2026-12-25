void fill_tile(uint i, uint lane)
{
   uint seed = (i + 11u) * 2654435769u;
   tile[lane][0] = seed;
   tile[lane][1] = seed + 17u;
   tile[lane][2] = seed ^ 0xfedcba98u;
   tile[lane][3] = seed + 33u;
   tile[lane][4] = seed * 3u;
   tile[lane][5] = seed - 55u;
   tile[lane][6] = seed ^ 0x76543210u;
   tile[lane][7] = seed - 77u;
   tile[lane][8] = ~seed;
}

uint read_tile(uint lane)
{
   uint peer = (lane + 7u) & 63u;
   uint col = 2u + (lane & 3u);
   uint a = tile[peer][col + 2u];
   uint b = tile[peer][col - 2u];
   uint c = tile[peer][col];
   uint d = tile[peer][col + 3u];
   return (a ^ b) + c * 31u + d;
}
