#include "PostCommon.hlsli"

Texture2D g_src : register(t0);

// 3×3 텐트 필터로 확대. 결과는 AdditiveBlend로 위 밉에 더해짐
float4 main(float4 pos : SV_POSITION) : SV_TARGET
{
    float2 uv = pos.xy * g_post.invSize;
    float2 t = g_post.srcTexelSize * g_post.bloomParam; // 반경 (텍셀 단위)
#define S(x, y) g_src.SampleLevel(g_linearClamp, uv + t * float2(x, y), 0).rgb
    float3 r = S(0, 0) * 4.0
             + (S(0, 1) + S(-1, 0) + S(1, 0) + S(0, -1)) * 2.0
             + (S(-1, 1) + S(1, 1) + S(-1, -1) + S(1, -1));
#undef S
    return float4(r / 16.0, 1.0);
}