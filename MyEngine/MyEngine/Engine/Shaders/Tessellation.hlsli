#ifndef TESSELLATION_HLSLI
#define TESSELLATION_HLSLI

#include "SceneCommon.hlsli"

// 제어점: 월드 공간까지만 변환 (투영은 변위 뒤 DS에서)
struct TessControlPoint
{
    float3 posWorld : POSITION;
    float3 normalWorld : NORMAL;
    float2 texcoord : TEXCOORD;
    float4 tangentWorld : TANGENT;
};

// 패치마다 1번 계산하는 값
struct PatchConstants
{
    float edges[3] : SV_TessFactor;
    float inside : SV_InsideTessFactor;
    float3 dPdu : DPDU;
    float3 dPdv : DPDV;
};

#endif