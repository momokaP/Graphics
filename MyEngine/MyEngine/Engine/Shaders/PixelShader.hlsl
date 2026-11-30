#include "SceneCommon.hlsli"

float3 BlinnPhong(float3 lightStrength, float3 lightVec, float3 normal,
                   float3 toEye, MaterialConstants mat)
{
    float3 halfway = normalize(toEye + lightVec);
    float hdotn = dot(halfway, normal);
    float3 specular = mat.specular * pow(max(hdotn, 0.0f), mat.shininess);

    return mat.ambient + (mat.diffuse + specular) * lightStrength;
}

float3 ComputeDirectionalLight(Light L, MaterialConstants mat, float3 normal,
                                float3 toEye)
{
    float3 lightVec = -L.direction;

    float ndotl = max(dot(lightVec, normal), 0.0f);
    float3 lightStrength = L.strength * ndotl;

    // Luna DX12 책에서는 Specular 계산에도
    // Lambert's law가 적용된 lightStrength를 사용합니다.
    return BlinnPhong(lightStrength, lightVec, normal, toEye, mat);
}

float CalcAttenuation(float d, float falloffStart, float falloffEnd)
{
    // Linear falloff
    return saturate((falloffEnd - d) / (falloffEnd - falloffStart));
}

float3 ComputePointLight(Light L, MaterialConstants mat, float3 pos, float3 normal,
                          float3 toEye)
{
    float3 lightVec = L.position - pos;

    // 쉐이딩할 지점부터 조명까지의 거리 계산
    float d = length(lightVec);

    // 너무 멀면 조명이 적용되지 않음
    if (d > L.fallOffEnd)
    {
        return float3(0.0, 0.0, 0.0);
    }
    else
    {
        lightVec /= d;

        float ndotl = max(dot(lightVec, normal), 0.0f);
        float3 lightStrength = L.strength * ndotl;

        float att = CalcAttenuation(d, L.fallOffStart, L.fallOffEnd);
        lightStrength *= att;

        return BlinnPhong(lightStrength, lightVec, normal, toEye, mat);
    }
}

float3 ComputeSpotLight(Light L, MaterialConstants mat, float3 pos, float3 normal,
                         float3 toEye)
{
    float3 lightVec = L.position - pos;

    // 쉐이딩할 지점부터 조명까지의 거리 계산
    float d = length(lightVec);

    // 너무 멀면 조명이 적용되지 않음
    if (d > L.fallOffEnd)
    {
        return float3(0.0f, 0.0f, 0.0f);
    }
    else
    {
        lightVec /= d;

        float ndotl = max(dot(lightVec, normal), 0.0f);
        float3 lightStrength = L.strength * ndotl;

        float att = CalcAttenuation(d, L.fallOffStart, L.fallOffEnd);
        lightStrength *= att;

        float spotFactor = pow(max(-dot(lightVec, L.direction), 0.0f), L.spotPower);
        lightStrength *= spotFactor;

        return BlinnPhong(lightStrength, lightVec, normal, toEye, mat);
    }
    
    // if에 else가 없을 경우 경고 발생
    // warning X4000: use of potentially uninitialized variable
}

Texture2D g_albedo : register(t0);

float3 ACESFilm(float3 x)   // 근사 ACES 톤매핑
{
    return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14));
}

// Schlick approximation: Eq. 9.17 in "Real-Time Rendering 4th Ed."
// fresnelR0는 물질의 고유 성질
// Water : (0.02, 0.02, 0.02)
// Glass : (0.08, 0.08, 0.08)
// Plastic : (0.05, 0.05, 0.05)
// Gold: (1.0, 0.71, 0.29)
// Silver: (0.95, 0.93, 0.88)
// Copper: (0.95, 0.64, 0.54)
float3 SchlickFresnel(float3 fresnelR0, float3 normal, float3 toEye)
{
    // 참고 자료들
    // THE SCHLICK FRESNEL APPROXIMATION by Zander Majercik, NVIDIA
    // http://psgraphics.blogspot.com/2020/03/fresnel-equations-schlick-approximation.html
    
    float normalDotView = saturate(dot(normal, toEye));

    float f0 = 1.0f - normalDotView; // 90도이면 f0 = 1, 0도이면 f0 = 0

    // 1.0 보다 작은 값은 여러 번 곱하면 더 작은 값이 됩니다.
    // 0도 -> f0 = 0 -> fresnelR0 반환
    // 90도 -> f0 = 1.0 -> float3(1.0) 반환
    // 0도에 가까운 가장자리는 Specular 색상, 90도에 가까운 안쪽은 고유 색상(fresnelR0)
    return fresnelR0 + (1.0f - fresnelR0) * pow(f0, 5.0);
}

float4 main(PSInput input) : SV_TARGET
{
    float3 N = normalize(input.normalWorld); // 보간된 노멀 재정규화
    float3 toEye = normalize(g_frame.eyeWorld - input.posWorld);

    // ── 표면 색: 머티리얼 색 × 텍스처 ──
    float3 albedo = g_material.useTexture ? g_albedo.Sample(g_anisoWrap, input.texcoord).rgb
                                          : float3(1.0, 1.0, 1.0);
    MaterialConstants mat = g_material; // 로컬 복사본을 수정
    mat.diffuse *= albedo; // 직접광과 IBL 디퓨즈 모두 텍스처 색을 따름
    mat.ambient *= albedo;

    // ── 직접광 ──
    float3 direct = float3(0.0, 0.0, 0.0);
    int i = 0;
    [unroll]
    for (i = 0; i < NUM_DIR_LIGHTS; ++i)
        direct += ComputeDirectionalLight(g_frame.lights[i], mat, N, toEye);
    [unroll]
    for (i = NUM_DIR_LIGHTS; i < NUM_DIR_LIGHTS + NUM_POINT_LIGHTS; ++i)
        direct += ComputePointLight(g_frame.lights[i], mat, input.posWorld, N, toEye);
    [unroll]
    for (i = NUM_DIR_LIGHTS + NUM_POINT_LIGHTS; i < MAX_LIGHTS; ++i)
        direct += ComputeSpotLight(g_frame.lights[i], mat, input.posWorld, N, toEye);

    // ── IBL ──
    float3 R = reflect(-toEye, N);
    float roughness = sqrt(2.0 / (mat.shininess + 2.0));
    uint w, h, mipCount;
    g_specularMap.GetDimensions(0, w, h, mipCount);
    float lod = roughness * (mipCount - 1);

    float3 irradiance = g_irradianceMap.Sample(g_linearClamp, N).rgb;
    float3 prefiltered = g_specularMap.SampleLevel(g_linearClamp, R, lod).rgb;
    float3 F = SchlickFresnel(mat.fresnelR0, N, toEye);

    float3 iblDiffuse = irradiance * mat.diffuse; // albedo는 이미 mat.diffuse에 들어 있음
    float3 iblSpecular = prefiltered * mat.specular * F;

    // ── 림 ──
    float rim = 1.0 - saturate(dot(N, toEye));
    if (mat.useSmoothstep)
        rim = smoothstep(0.0, 1.0, rim);
    float3 rimTerm = pow(rim, mat.rimPower) * mat.rimColor * mat.rimStrength;
    
    return float4(direct + iblDiffuse + iblSpecular + rimTerm, 1.0);
}

//float4 main(PSInput input) : SV_TARGET
//{   
//    const MaterialConstants material = g_material;
    
//    float3 toEye = normalize(g_frame.eyeWorld - input.posWorld);

//    float3 color = float3(0.0, 0.0, 0.0);
    
//    int i = 0;
    
//    // https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx-graphics-hlsl-for
//    // https://forum.unity.com/threads/what-are-unroll-and-loop-when-to-use-them.1283096/
    
//    [unroll] // warning X3557: loop only executes for 1 iteration(s), forcing loop to unroll
//    for (i = 0; i < NUM_DIR_LIGHTS; ++i)
//    {
//        color += ComputeDirectionalLight(g_frame.lights[i], material, input.normalWorld, toEye);
//    }
    
//    [unroll]
//    for (i = NUM_DIR_LIGHTS; i < NUM_DIR_LIGHTS + NUM_POINT_LIGHTS; ++i)
//    {
//        color += ComputePointLight(g_frame.lights[i], material, input.posWorld, input.normalWorld, toEye);
//    }
    
//    [unroll]
//    for (i = NUM_DIR_LIGHTS + NUM_POINT_LIGHTS; i < NUM_DIR_LIGHTS + NUM_POINT_LIGHTS + NUM_SPOT_LIGHTS; ++i)
//    {
//        color += ComputeSpotLight(g_frame.lights[i], material, input.posWorld, input.normalWorld, toEye);
//    }
    
//    //return float4(color, 1.0);
//    float rim = (1.0 - dot(input.normalWorld, toEye));
    
//    if (material.useSmoothstep)
//        rim = smoothstep(0.0, 1.0, rim);
//    rim = pow(abs(rim), material.rimPower);
//    color += rim * material.rimColor * material.rimStrength;

//    // return g_textureCube0.Sample(g_linearSampler, reflect(-toEye, input.normalWorld));
    
//    {
//        float3 N = input.normalWorld;
//        float3 R = reflect(-toEye, N);

//        // Blinn-Phong 광택 → 거칠기 근사 (shininess 1 → 거침, 256 → 매끈)
//        float roughness = sqrt(2.0 / (material.shininess + 2.0));

//        uint w, h, mipCount;
//        g_specularMap.GetDimensions(0, w, h, mipCount); // g_textureCubeSpecular
//        float lod = roughness * (mipCount - 1);

//        float3 irradiance = g_irradianceMap.Sample(g_linearClamp, N).rgb; // g_textureCubeDiffuse, g_linearSampler
//        float3 prefiltered = g_specularMap.SampleLevel(g_linearClamp, R, lod).rgb; // g_textureCubeSpecular

//        float3 albedo = material.useTexture ? g_albedo.Sample(g_anisoWrap, input.texcoord).rgb   // g_texture0, 샘플러 변경
//                                    : float3(1.0, 1.0, 1.0);
//        float3 F = SchlickFresnel(material.fresnelR0, N, toEye);

//        float3 diffuse = irradiance * material.diffuse * albedo;
//        float3 specular = prefiltered * material.specular * F;

//        return float4(diffuse + specular + color, 1.0);
//    }
//}