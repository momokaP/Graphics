#include "SceneCommon.hlsli"
#include "Pbr.hlsli"
#include "Toon.hlsli"

Texture2D g_albedo : register(t0);

float3 F_SchlickRoughness(float3 F0, float NdotV, float roughness)
{
    float3 Fr = max(float3(1.0 - roughness, 1.0 - roughness, 1.0 - roughness), F0);
    return F0 + (Fr - F0) * pow(1.0 - NdotV, 5.0);

}

float4 main(PSInput input) : SV_TARGET
{
    MaterialConstants mat = g_material;
    float3 N = normalize(input.normalWorld); // 보간된 노멀 재정규화
    float3 V = normalize(g_frame.eyeWorld - input.posWorld);

    // ── 머티리얼 입력 ──
    float3 baseColor = mat.baseColor;
    if (mat.textureFlags & MAT_TEX_BASECOLOR)
        baseColor *= g_albedo.Sample(g_anisoWrap, input.texcoord).rgb;
    float metallic = saturate(mat.metallic);
    float roughness = clamp(mat.roughness, kMinRoughness, 1.0);
    
    // ── 직접광 ──
    float3 direct = 0.0;
    int i = 0;
    [unroll]
    for (i = 0; i < NUM_DIR_LIGHTS; ++i)
    {
        Light Lt = g_frame.lights[i];
        direct += CookTorrance(N, V, -Lt.direction, Lt.strength, baseColor, metallic, roughness);
    }
    [unroll]
    for (i = NUM_DIR_LIGHTS; i < NUM_DIR_LIGHTS + NUM_POINT_LIGHTS; ++i)
    {
        Light Lt = g_frame.lights[i];
        float3 toL = Lt.position - input.posWorld;
        float d = max(length(toL), 1e-4);
        float3 radiance = Lt.strength * DistanceAttenuation(d, Lt.fallOffEnd);
        direct += CookTorrance(N, V, toL / d, radiance, baseColor, metallic, roughness);
    }
    [unroll]
    for (i = NUM_DIR_LIGHTS + NUM_POINT_LIGHTS; i < MAX_LIGHTS; ++i)
    {
        Light Lt = g_frame.lights[i];
        float3 toL = Lt.position - input.posWorld;
        float d = max(length(toL), 1e-4);
        float3 L = toL / d;
        float spot = pow(max(dot(-L, Lt.direction), 1e-4), max(Lt.spotPower, 1.0));
        float3 radiance = Lt.strength * DistanceAttenuation(d, Lt.fallOffEnd) * spot;
        direct += CookTorrance(N, V, L, radiance, baseColor, metallic, roughness);
    }
    
    // ── IBL ──
    float NdotV = saturate(dot(N, V));
    float3 F0 = lerp(float3(0.04, 0.04, 0.04), baseColor, metallic);
    
    float3 irradiance = g_irradianceMap.Sample(g_linearClamp, N).rgb;
    uint w, h, mipCount;
    g_specularMap.GetDimensions(0, w, h, mipCount);
    float3 R = reflect(-V, N);
    float3 prefiltered = g_specularMap.SampleLevel(g_linearClamp, R, roughness * (mipCount - 1)).rgb;
    float2 brdf = g_brdfLut.SampleLevel(g_linearClamp, float2(NdotV, roughness), 0);
    
    uint flags = g_frame.iblFlags;
    float3 diffuseIBL, specularIBL;
    if (flags & IBL_LUT)
    {
        float3 FssEss = F0 * brdf.x + brdf.y; // 단일 산란 정반사 에너지
        if(flags & IBL_MULTISCATTER)
        {
            // Fdez-Agüera 2019: 미세면 사이에서 여러 번 튕긴 빛(LUT가 버린 1 − Ess)을 되돌림
            float Ess = brdf.x + brdf.y;
            float Ems = 1.0 - Ess;
            float3 Favg = F0 + (1.0 - F0) / 21.0;
            float3 Fms = FssEss * Favg / max(1.0 - Ems * Favg, 1e-4);
            specularIBL = FssEss * prefiltered + Fms * Ems * irradiance;
            diffuseIBL = baseColor * (1.0 - metallic) * max(1.0 - FssEss - Fms * Ems, 0.0) * irradiance;
        }
        else
        {
            float3 kd = (1.0 - F_SchlickRoughness(F0, NdotV, roughness)) * (1.0 - metallic);
            specularIBL = FssEss * prefiltered;
            diffuseIBL = kd * baseColor * irradiance;
        }
    }
    else
    {
        float3 F = F_SchlickRoughness(F0, NdotV, roughness);
        float3 kd = (1.0 - F) * (1.0 - metallic);
        specularIBL = prefiltered * F;
        diffuseIBL = kd * baseColor * irradiance;

    }
    if (!(flags & IBL_DIFFUSE))
        diffuseIBL = 0.0;
    if (!(flags & IBL_SPECULAR))
        specularIBL = 0.0;
    
    float3 ambient = (diffuseIBL + specularIBL) * mat.ao;

    float3 color = direct + ambient + mat.emissive;
    color += RimLight(N, V, mat);
    return float4(color, 1.0);
}