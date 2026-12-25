RWStructuredBuffer<uint> values : register(u0);
cbuffer Params : register(b0) { uint base; uint step_id; }

[numthreads(64, 1, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    uint i = base + tid.x;
    values[i] = values[i] * 1664525u + 1013904223u + i + step_id;
}
