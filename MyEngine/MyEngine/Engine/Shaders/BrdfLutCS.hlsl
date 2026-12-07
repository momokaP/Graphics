// BrdfLutCS.hlsl — split-sum의 BRDF 적분 (A, B)을 LUT로 굽는다
//   x = N·V (0→1),  y = roughness (0 = 위쪽 행 = 매끈)
#include "Pbr.hlsli"

RWTexture2D<float2> g_lut : register(u0);

static const uint kSampleCount = 1024;

float2 IntegrateBRDF(float NdotV, float roughness)
{
    // N = +Z로 고정해도 됨: 결과는 N과 V 사이 각도에만 의존 (등방성)
    float3 V = float3(sqrt(1.0 - NdotV * NdotV), 0.0, NdotV);
    float A = 0.0, B = 0.0;
    
    for (uint i = 0; i < kSampleCount; ++i)
    {
        float3 H = ImportanceSampleGGX(Hammersley(i, kSampleCount), roughness);
        float3 L = 2.0 * dot(V, H) * H - V;
        
        float NdotL = saturate(L.z);
        float NdotH = saturate(H.z);
        float VdotH = saturate(dot(V, H));
        if (NdotL > 0.0)
        {
            // f·(n·l) / pdf 에서 D가 약분됨 (pdf = D·(n·h) / (4·(v·h)))
            float G = G_SmithIBL(NdotV, NdotL, roughness);
            float Gvis = G * VdotH / max(NdotH * NdotV, 1e-4);
            float Fc = pow(1.0 - VdotH, 5.0);
            A += (1.0 - Fc) * Gvis;
            B += Fc * Gvis;
        }
    }
    return float2(A, B) / float(kSampleCount);
}

[numthreads(8, 8, 1)]
void main( uint3 id : SV_DispatchThreadID )
{
    uint w, h;
    g_lut.GetDimensions(w, h);
    if (id.x >= w || id.y >= h)
        return; // 크기가 8의 배수가 아닐 때 대비

    float NdotV = (id.x + 0.5) / w; // 텍셀 중심
    float roughness = (id.y + 0.5) / h;
    g_lut[id.xy] = IntegrateBRDF(NdotV, roughness);

}