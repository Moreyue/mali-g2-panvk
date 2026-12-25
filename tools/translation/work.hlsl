RWStructuredBuffer<uint> values : register(u0);
cbuffer Params : register(b0) { uint base; uint step_id; }
#ifdef BENCH_SHARED
groupshared uint tile[64][9];
#include "tile.inc"
#endif

[numthreads(64, 1, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    uint i = base + tid.x;
    uint value = values[i] * 1664525u + 1013904223u + i + step_id;
#ifdef BENCH_SHARED
    uint lane = tid.x & 63u;
    fill_tile(i, lane);
    GroupMemoryBarrierWithGroupSync();
    value += read_tile(lane) * (step_id + 1u);
#endif
    values[i] = value;
}
