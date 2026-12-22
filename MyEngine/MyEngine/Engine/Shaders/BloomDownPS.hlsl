#include "PostCommon.hlsli"

Texture2D g_src : register(t0);

float Luma(float3 c)
{
    return dot(c, float3(0.2126, 0.7152, 0.0722));
}

float KarisWeight(float3 c)
{
    return 1.0 / (1.0 + Luma(c));
}

// 13탭 다운샘플: 겹치는 2×2 상자 5개의 가중 평균 → 계단(앨리어싱) 없이 1/2로 축소
float4 main(float4 pos : SV_POSITION) : SV_TARGET
{
    float2 uv = pos.xy * g_post.invSize;
    float2 t = g_post.srcTexelSize;
#define S(x, y) g_src.SampleLevel(g_linearClamp, uv + t * float2(x, y), 0).rgb
    float3 a = S(-2, 2), b = S(0, 2), c = S(2, 2);
    float3 d = S(-2, 0), e = S(0, 0), f = S(2, 0);
    float3 g = S(-2, -2), h = S(0, -2), i = S(2, -2);
    float3 j = S(-1, 1), k = S(1, 1);
    float3 l = S(-1, -1), m = S(1, -1);
#undef S

    float3 g0 = (a + b + d + e) * 0.25, g1 = (b + c + e + f) * 0.25; // 바깥 상자 4개
    float3 g2 = (d + e + g + h) * 0.25, g3 = (e + f + h + i) * 0.25;
    float3 g4 = (j + k + l + m) * 0.25;
    
    float w0 = 0.125, w1 = 0.125, w2 = 0.125, w3 = 0.125, w4 = 0.5;
    if (g_post.flags & POST_FLAG_KARIS)
    {
        w0 *= KarisWeight(g0);
        w1 *= KarisWeight(g1);
        w2 *= KarisWeight(g2);
        w3 *= KarisWeight(g3);
        w4 *= KarisWeight(g4);
    }
    float3 result = (g0 * w0 + g1 * w1 + g2 * w2 + g3 * w3 + g4 * w4) / (w0 + w1 + w2 + w3 + w4);    
    return float4(result, 1.0f);
}