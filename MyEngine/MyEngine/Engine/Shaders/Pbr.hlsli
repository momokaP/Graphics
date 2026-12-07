// Pbr.hlsli — Cook-Torrance BRDF (GGX / Smith-Schlick-GGX / Schlick)
#ifndef PBR_HLSLI
#define PBR_HLSLI

static const float PI = 3.14159265359;
static const float kMinRoughness = 0.045; // 0이면 하이라이트가 무한히 날카로워져 앨리어싱·발산

// D: 미세면 법선 분포 (GGX / Trowbridge-Reitz)
float D_GGX(float NdotH, float alpha)
{
    float a2 = alpha * alpha;
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}

// G: Smith 기하 감쇠, Schlick-GGX 근사 (직접광용 k)
float G1_SchlickGGX(float NdotX, float k)
{
    return NdotX / (NdotX * (1.0 - k) + k);
}
float G_Smith(float NdotV, float NdotL, float roughness)
{
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return G1_SchlickGGX(NdotV, k) * G1_SchlickGGX(NdotL, k);
}

// F: Schlick 프레넬
float3 F_Schlick(float3 F0, float cosTheta)
{
    return F0 + (1.0 - F0) * pow(1.0 - cosTheta, 5.0);

}

// 광원 하나의 반사광. radiance = 표면에 도달한 빛 (색 × 세기 × 감쇠)
float3 CookTorrance(float3 N, float3 V, float3 L, float3 radiance,
                    float3 baseColor, float metallic, float roughness)
{
    float NdotL = saturate(dot(N, L));
    if (NdotL <= 0.0)
        return 0.0;
    
    float3 H = normalize(V + L);
    float NdotV = saturate(dot(N, V));
    float NdotH = saturate(dot(N, H));
    float VdotH = saturate(dot(V, H));

    float alpha = roughness * roughness;
    float3 F0 = lerp(float3(0.04, 0.04, 0.04), baseColor, metallic);
    
    float D = D_GGX(NdotH, alpha);
    float G = G_Smith(NdotV, NdotL, roughness);
    float3 F = F_Schlick(F0, VdotH);
    
    float3 specular = D * G * F / max(4.0 * NdotV * NdotL, 1e-4);
    float3 kd = (1.0 - F) * (1.0 - metallic);
    float3 diffuse = kd * baseColor / PI;
    
    return (diffuse + specular) * radiance * NdotL;

}

float DistanceAttenuation(float d, float radius)
{
    float ratio = d / radius;
    float window = saturate(1.0 - ratio * ratio * ratio * ratio);
    return (window * window) / (d * d + 1.0);
}

// 저불일치(low-discrepancy) 수열: 무작위보다 고르게 퍼져 적은 샘플로 빨리 수렴
float2 Hammersley(uint i, uint count)
{
    return float2(float(i) / float(count), reversebits(i) * 2.3283064365386963e-10); // 비트 뒤집기 / 2^32
}

// GGX 분포에 비례하게 하프 벡터 H를 뽑음 (탄젠트 공간, N = +Z)
float3 ImportanceSampleGGX(float2 Xi, float roughness)
{
    float a = roughness * roughness;
    float phi = 2.0 * PI * Xi.x;
    float cosTheta = sqrt((1.0 - Xi.y) / (1.0 + (a * a - 1.0) * Xi.y));
    float sinTheta = sqrt(1.0 - cosTheta * cosTheta);
    return float3(sinTheta * cos(phi), sinTheta * sin(phi), cosTheta);
}

// IBL용 Smith G: k = α/2
float G_SmithIBL(float NdotV, float NdotL, float roughness)
{
    float k = (roughness * roughness) / 2.0;
    return G1_SchlickGGX(NdotV, k) * G1_SchlickGGX(NdotL, k);
}

#endif 