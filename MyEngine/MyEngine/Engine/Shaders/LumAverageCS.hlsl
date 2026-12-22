#include "ShaderInterop.h"

ConstantBuffer<ExposureConstants> g_c : register(b0);
RWByteAddressBuffer g_histogram : register(u0);
RWStructuredBuffer<float> g_exposure : register(u1);

groupshared uint gs_count[HISTOGRAM_BINS];
groupshared uint gs_max;

[numthreads(HISTOGRAM_BINS, 1, 1)]
void main( uint gi : SV_GroupIndex)
{
    gs_count[gi] = g_histogram.Load(gi * 4);
    g_histogram.Store(gi * 4, 0); // 다음 프레임을 위해 비움
    if (gi == 0)
        gs_max = 1;
    GroupMemoryBarrierWithGroupSync();
    if (gi > 0)
        InterlockedMax(gs_max, gs_count[gi]);

    if (gi == 0) // 256칸 누적은 스레드 하나로 충분
    {
        float total = 0;
        for (uint i = 1; i < HISTOGRAM_BINS; ++i)
            total += gs_count[i];
        float lo = total * g_c.lowPercent, hi = total * g_c.highPercent;
        
        float acc = 0, sumW = 0, sumLog = 0;
        for (uint b = 1; b < HISTOGRAM_BINS; ++b)
        {
            float cnt = gs_count[b];
            float inRange = clamp(acc + cnt, lo, hi) - clamp(acc, lo, hi); // 이 칸 중 [lo, hi]에 드는 개수
            acc += cnt;
            float logLum = g_c.minLogLum + ((b - 1) + 0.5) / 254.0 * g_c.logLumRange;
            sumLog += inRange * logLum;
            sumW += inRange;
        }
        float target = sumW > 0 ? exp2(sumLog / sumW) : 0.18;
        
        float prev = g_exposure[EXPOSURE_ADAPTED_LUM];
        if (!(prev > 0.0) || isinf(prev))
            prev = target;
        float speed = target > prev ? g_c.adaptSpeedUp : g_c.adaptSpeedDown;
        float adapted = prev + (target - prev) * (1.0 - exp(-g_c.deltaTime * speed));

        g_exposure[EXPOSURE_ADAPTED_LUM] = adapted;
        g_exposure[EXPOSURE_VALUE] = 0.18 / max(adapted, 1e-5) * exp2(g_c.exposureCompensation);
        g_exposure[EXPOSURE_TARGET_LUM] = target;
        g_exposure[EXPOSURE_ADAPTED_BIN] = saturate((log2(adapted) - g_c.minLogLum) / g_c.logLumRange) * 254.0 + 1.0;
    }
    GroupMemoryBarrierWithGroupSync();
    g_exposure[EXPOSURE_HIST_OFFSET + gi] = float(gs_count[gi]) / float(gs_max);

}