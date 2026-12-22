#ifndef TONEMAP_HLSLI
#define TONEMAP_HLSLI

#include "ShaderInterop.h"

float Luma(float3 c)
{
    return dot(c, float3(0.2126, 0.7152, 0.0722));
}

// ── Narkowicz (기존, 비교용) ──
float3 ACESNarkowicz(float3 x)
{
    return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14));
}

// ── ACES fitted (Stephen Hill): sRGB → ACES 색공간 → RRT+ODT 근사 → sRGB ──
//   static const 행렬은 소스에 쓴 행 그대로 (-Zpr은 상수 버퍼 메모리 배치에만 영향)
static const float3x3 kACESIn = { 0.59719, 0.35458, 0.04823, 0.07600, 0.90834, 0.01566, 0.02840, 0.13383, 0.83777 };
static const float3x3 kACESOut = { 1.60475, -0.53108, -0.07367, -0.10208, 1.10813, -0.00605, -0.00327, -0.07276, 1.07602 };

float3 RRTAndODTFit(float3 v)
{
    float3 a = v * (v + 0.0245786) - 0.000090537;
    float3 b = v * (0.983729 * v + 0.4329510) + 0.238081;
    return a / b;
}
float3 ACESFitted(float3 c)
{
    c = mul(kACESIn, c);
    c = RRTAndODTFit(c);
    return saturate(mul(kACESOut, c));
}

// ── AgX (Sobotka, 최소 구현) ──
//   원본 GLSL의 mat3(...)은 열 우선 → HLSL에서는 같은 숫자로 mul(v, M)
float3 AgXContrast(float3 x)
{
    float3 x2 = x * x, x4 = x2 * x2;
    return 15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4 - 6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232;
}

float3 AgX(float3 c)
{
    static const float3x3 kIn =
    {
        0.842479062253094, 0.0423282422610123, 0.0423756549057051,
        0.0784335999999992, 0.878468636469772, 0.0784336,
        0.0792237451477643, 0.0791661274605434, 0.879142973793104
    };
    static const float3x3 kOut =
    {
        1.19687900512017, -0.0528968517574562, -0.0529716355144438,
        -0.0980208811401368, 1.15190312990417, -0.0980434501171241,
        -0.0990297440797205, -0.0989611768448433, 1.15107367264116
    };
    const float minEv = -12.47393, maxEv = 4.026069;
    c = mul(c, kIn);
    c = clamp(log2(max(c, 1e-10)), minEv, maxEv);
    c = (c - minEv) / (maxEv - minEv);
    c = AgXContrast(c);
    c = mul(c, kOut);
    return pow(saturate(c), 2.2);
}

// ── Khronos PBR Neutral: 기본 색(baseColor)을 최대한 그대로 보여 주는 톤매퍼 ──
float3 PBRNetural(float3 c)
{
    const float startCompression = 0.8 - 0.04;
    const float desaturation = 0.15;
    float x = min(c.r, min(c.g, c.b));
    float offset = x < 0.08 ? x - 6.25 * x * x : 0.04;
    c -= offset;
    float peak = max(c.r, max(c.g, c.b));
    if (peak < startCompression)
        return c;
    const float d = 1.0 - startCompression;
    float newPeak = 1.0 - d * d / (peak + d - startCompression);
    c *= newPeak / peak;
    float g = 1.0 - 1.0 / (desaturation * (peak - newPeak) + 1.0);
    return lerp(c, newPeak.xxx, g);
}

float3 Tonemap(float3 c, uint op)
{
    switch (op)
    {
        case TONEMAP_ACES_NARKOWICZ:
            return ACESNarkowicz(c);
        case TONEMAP_ACES_FITTED:
            return ACESFitted(c);
        case TONEMAP_AGX:
            return AgX(c);
        case TONEMAP_PBR_NEUTRAL:
            return saturate(PBRNetural(c));
        default:
            return saturate(c);
    }
}

// ── sRGB 인코딩: 어두운 구간은 직선, 나머지는 2.4 지수 ──
float3 LinearToSRGB(float3 c)
{
    c = saturate(c);
    // 벡터 조건 → select (HLSL 2021)
    return select(c <= 0.0031308, 12.92 * c, 1.055 * pow(c, 1.0 / 2.4) - 0.055);
}

// ── 휘도 false color: 중간 회색(0.18) 기준 EV ──
float3 FalseColor(float3 exposed)
{
    static const float3 kRamp[7] =
    {
        float3(0.1, 0, 0.3), float3(0, 0, 1), float3(0, 0.7, 0.8), float3(0, 0.8, 0),
        float3(1, 1, 0), float3(1, 0.3, 0), float3(1, 1, 1)
    };
    float ev = log2(max(Luma(exposed), 1e-6) / 0.18);
    float t = clamp((ev + 6.0) / 12.0, 0.0, 1.0) * 6.0;
    uint i = min(uint(t), 5u);
    return lerp(kRamp[i], kRamp[i + 1], t - i);

}

#endif