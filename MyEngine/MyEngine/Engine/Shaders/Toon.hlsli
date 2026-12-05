#ifndef TOON_HLSLI
#define TOON_HLSLI

#include "ShaderInterop.h"

float3 RimLight(float3 N, float3 V, MaterialConstants m)
{
    float rim = 1.0 - saturate(dot(N, V));                 // 가장자리일수록 1
    if (m.textureFlags & MAT_RIM_SMOOTHSTEP)
        rim = smoothstep(0.0, 1.0, rim);
    rim = pow(max(rim, 1e-4), max(m.rimPower, 0.01));      // pow(0,0) NaN 방지
    return m.rimColor * m.rimStrength * rim;
}

#endif