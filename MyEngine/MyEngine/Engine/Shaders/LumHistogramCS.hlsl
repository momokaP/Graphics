#include "ShaderInterop.h"

ConstantBuffer<ExposureConstants> g_c : register(b0);
Texture2D<float4> g_scene : register(t0);
RWByteAddressBuffer g_histogram : register(u0);

groupshared uint gs_hist[HISTOGRAM_BINS];

uint LumToBin(float3 c)
{
    float lum = dot(c, float3(0.2126, 0.7152, 0.0722));
    if (lum < 1e-5)
        return 0;
    float t = saturate((log2(lum) - g_c.minLogLum) / g_c.logLumRange);
    return uint(t * 254.0 + 1.0);
}

uint FirstLane(uint4 m)
{
    return m.x ? firstbitlow(m.x) : m.y ? 32 + firstbitlow(m.y)
         : m.z ? 64 + firstbitlow(m.z) : 96 + firstbitlow(m.w);
}

[numthreads(16, 16, 1)]
void main( uint3 id : SV_DispatchThreadID , uint gi : SV_GroupIndex)
{
    gs_hist[gi] = 0;
    GroupMemoryBarrierWithGroupSync();
    
    if (id.x < g_c.width && id.y < g_c.height)
    {
        uint bin = LumToBin(g_scene.Load(int3(id.xy + uint2(g_c.originX, g_c.originY), 0)).rgb);
        uint4 same = WaveMatch(bin);
        if (WaveGetLaneIndex() == FirstLane(same))
            InterlockedAdd(gs_hist[bin], dot(countbits(same), uint4(1, 1, 1, 1)));
    }
    GroupMemoryBarrierWithGroupSync();
    
    if (gs_hist[gi]>0)
        g_histogram.InterlockedAdd(gi * 4, gs_hist[gi]);

}