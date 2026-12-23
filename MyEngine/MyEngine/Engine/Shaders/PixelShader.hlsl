#include "SceneCommon.hlsli"
#include "Pbr.hlsli"
#include "Toon.hlsli"

float3 F_SchlickRoughness(float3 F0, float NdotV, float roughness)
{
    float3 Fr = max(float3(1.0 - roughness, 1.0 - roughness, 1.0 - roughness), F0);
    return F0 + (Fr - F0) * pow(1.0 - NdotV, 5.0);

}

float2 ParallaxOcclusion(float2 uv, float3 Vts, float scale, float maxSteps)
{
    float numLayers = lerp(maxSteps, maxSteps * 0.25, saturate(Vts.z)); // 비스듬할수록 촘촘히
    float layerDepth = 1.0 / numLayers;
    float2 shift = Vts.xy / max(Vts.z, 0.05) * scale; // 깊이 1까지 내려갈 때 UV 이동량
    float2 dUV = shift / numLayers;
    
    float2 dx = ddx(uv), dy = ddy(uv);
    float2 cur = uv;
    float curDepth = 0.0;
    float mapDepth = 1.0 - g_heightMap.SampleGrad(g_linearWrap, cur, dx, dy).r;
    
    [loop]
    for (int i = 0; i < 128 && curDepth < mapDepth; ++i)
    {
        cur -= dUV;
        curDepth += layerDepth;
        mapDepth = 1.0 - g_heightMap.SampleGrad(g_linearWrap, cur, dx, dy).r;
    }
    
    float2 prev = cur + dUV;
    float after = mapDepth - curDepth;
    float before = (1.0 - g_heightMap.SampleGrad(g_linearWrap, prev, dx, dy).r) - (curDepth - layerDepth);
    float denom = after - before;
    float w = abs(denom) > 1e-6 ? after / denom : 0.0;
    return lerp(cur, prev, w);
}

// 캐스케이드 c 하나의 그림자 (1 = 빛 받음). 바이어스는 모두 이 캐스케이드의 텍셀 단위
float SampleCascade(uint c, float3 posWorld, float3 Ng, float3 L, float NdotL, float tanTheta)
{
    float tex = g_frame.cascadeTexelWorld[c];
    float3 p = posWorld
    + Ng * (g_frame.shadowNormalOffset * tex * (1.0 - NdotL)) // 노멀 오프셋
    + L * ((g_frame.shadowBias + g_frame.shadowSlopeBias * min(tanTheta, 10.0)) * tex); // 빛 쪽으로 당김
    float4 lp = mul(float4(p, 1.0f), g_frame.cascadeViewProj[c]);
    float3 ndc = lp.xyz / lp.w;
    float2 uv = ndc.xy * float2(0.5, -0.5) + 0.5;
    if (any(uv < 0.0) || any(uv > 1.0))
        return 1.0;
    
    float texel = 1.0 / CASCADE_SIZE;
    int r = int(g_frame.shadowPcfRadius);
    float sum = 0.0;
    for (int y = -r; y <= r; ++y)
        for (int x = -r; x <= r; ++x)
            sum += g_shadowMap.SampleCmpLevelZero(g_shadowCmp, float3(uv + float2(x, y) * texel, c), saturate(ndc.z));
    return sum / float((2 * r + 1) * (2 * r + 1));
}

// 픽셀의 카메라 깊이로 캐스케이드를 고르고, 끝부분에서는 다음 캐스케이드와 섞음
float ShadowFactor(float3 posWorld, float3 Ng, float3 L, out uint cascade)
{
    float NdotL = saturate(dot(Ng, L));
    float tanTheta = sqrt(1.0 - NdotL * NdotL) / max(NdotL, 0.05);
    float depth = mul(float4(posWorld, 1.0f), g_frame.view).z;
    
    uint count = g_frame.cascadeCount;
    cascade = count;
    [loop]
    for (uint c = 0; c < count; ++c)
        if (depth < g_frame.cascadeSplits[c])
        {
            cascade = c;
            break;
        }
    if (cascade >= count)
        return 1.0;
    
    float s = SampleCascade(cascade, posWorld, Ng, L, NdotL, tanTheta);
    
    float end = g_frame.cascadeSplits[cascade];
    float begin = cascade == 0 ? 0.0 : g_frame.cascadeSplits[cascade - 1];
    float bandStart = end - (end - begin) * g_frame.cascadeBlend;
    if (g_frame.cascadeBlend > 0.0 && depth > bandStart)
    {
        float t = saturate((depth - bandStart) / max(end - bandStart, 1e-4));
        float next = (cascade + 1 < count) ? SampleCascade(cascade + 1, posWorld, Ng, L, NdotL, tanTheta) : 1.0;
        s = lerp(s, next, t);
    }
    return s;
}

float4 main(PSInput input) : SV_TARGET
{
    MaterialConstants mat = g_material;
    uint textureFlags = mat.textureFlags;
    float3 V = normalize(g_frame.eyeWorld - input.posWorld);
    float3 Ng = normalize(input.normalWorld);

    // ── 탄젠트 프레임 (보간으로 틀어진 직교성을 다시 맞춤) ──
    float3 T = input.tangentWorld.xyz - Ng * dot(Ng, input.tangentWorld.xyz);
    T = normalize(T + 1e-6);
    float3 B = cross(Ng, T) * input.tangentWorld.w;
    
    float2 uv = input.texcoord * mat.uvScale;
    
    if ((textureFlags & MAT_POM) && (textureFlags & MAT_TEX_HEIGHT))
    {
        float3 Vts = float3(dot(V, T), dot(V, B), dot(V, Ng));
        uv = ParallaxOcclusion(uv, Vts, mat.heightScale, mat.pomMaxSteps);
    }
    
    // ── 머티리얼 입력 ──
    float4 baseSample = float4(1, 1, 1, 1);
    if (textureFlags & MAT_TEX_BASECOLOR)
        baseSample = g_baseColorMap.Sample(g_anisoWrap, uv);
    if (textureFlags & MAT_ALPHA_MASK)
        clip(baseSample.a - mat.alphaCutoff);
    float3 baseColor = mat.baseColor * baseSample.rgb;
    
    float3 N = Ng;
    if (textureFlags & MAT_TEX_NORMAL)
    {
        float3 nTS = g_normalMap.Sample(g_anisoWrap, uv).xyz * 2.0 - 1.0;
        if (textureFlags & MAT_NORMAL_FLIP_Y)
            nTS.y = -nTS.y;
        nTS.xy *= mat.normalScale;
        N = normalize(nTS.x * T + nTS.y * B + nTS.z * Ng);
    }
    
    float metallic = mat.metallic, roughness = mat.roughness, ao = mat.ao;
    if (textureFlags & MAT_TEX_ORM)
    {
        float3 orm = g_ormMap.Sample(g_anisoWrap, uv).rgb; // R = AO, G = roughness, B = metallic
        ao *= orm.r;
        roughness *= orm.g;
        metallic *= orm.b;
    }
    metallic = saturate(metallic);
    roughness = clamp(roughness, kMinRoughness, 1.0);
    
    // ── 스페큘러 AA: 픽셀 안의 노멀 변화만큼 roughness를 키워 하이라이트가 픽셀보다 작아지지 않게 ──
    {
        float3 dndx = ddx(N), dndy = ddy(N);
        float variance = 0.25 * (dot(dndx, dndx) + dot(dndy, dndy));
        float kernel = min(2.0 * variance, 0.18);
        float a2 = roughness * roughness * roughness * roughness;
        roughness = sqrt(sqrt(saturate(a2 + kernel)));
    }
    
    float3 emissive = mat.emissive;
    if (textureFlags & MAT_TEX_EMISSIVE)
        emissive *= g_emissiveMap.Sample(g_anisoWrap, uv).rgb;
    
    float shadow = 1.0;
    uint cascade = NUM_CASCADES;
    if(g_frame.shadowEnabled)
        shadow = ShadowFactor(input.posWorld, Ng, -normalize(g_frame.lights[0].direction), cascade);
    
    // ── 직접광 ──
    float3 direct = 0.0;
    int i = 0;
    [unroll]
    for (i = 0; i < NUM_DIR_LIGHTS; ++i)
    {
        Light Lt = g_frame.lights[i];
        direct += CookTorrance(N, V, -Lt.direction, Lt.strength, baseColor, metallic, roughness) * shadow;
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
    
    uint iblFlags = g_frame.iblFlags;
    float3 diffuseIBL, specularIBL;
    if (iblFlags & IBL_LUT)
    {
        float3 FssEss = F0 * brdf.x + brdf.y; // 단일 산란 정반사 에너지
        if (iblFlags & IBL_MULTISCATTER)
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
    if (!(iblFlags & IBL_DIFFUSE))
        diffuseIBL = 0.0;
    if (!(iblFlags & IBL_SPECULAR))
        specularIBL = 0.0;
    
    float3 ambient = (diffuseIBL + specularIBL) * ao;

    float3 color = direct + ambient + emissive;
    color += RimLight(N, V, mat);
    
    switch (g_frame.debugView)
    {
        case DEBUG_VIEW_NORMAL:
            return float4(N * 0.5 + 0.5, 1);
        case DEBUG_VIEW_TANGENT:
            return float4(T * 0.5 + 0.5, 1);
        case DEBUG_VIEW_UV:
            return float4(frac(uv), 0, 1);
        case DEBUG_VIEW_BASECOLOR:
            return float4(baseColor, 1);
        case DEBUG_VIEW_ROUGHNESS:
            return float4(roughness.xxx, 1);
        case DEBUG_VIEW_METALLIC:
            return float4(metallic.xxx, 1);
        case DEBUG_VIEW_AO:
            return float4(ao.xxx, 1);
        case DEBUG_VIEW_SHADOW:
            return float4(shadow.xxx, 1);
        case DEBUG_VIEW_CASCADES:
        {
            static const float3 kColors[4] = { float3(1, 0.3, 0.3), float3(0.3, 1, 0.3), float3(0.3, 0.5, 1), float3(1, 1, 0.3) };
            float3 c = cascade < NUM_CASCADES ? kColors[cascade] : float3(0.5, 0.5, 0.5);
            return float4(c * (0.35 + 0.65 * shadow), 1);
        }
    }
    return float4(color, 1.0);
}