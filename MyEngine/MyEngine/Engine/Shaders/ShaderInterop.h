// ShaderInterop.h — C++과 HLSL이 같이 include하는 파일
// ⚠ 규칙: float3 뒤에는 반드시 4바이트(float/uint)를 붙여 16바이트를 채울 것 (HLSL 패킹 규칙)
#ifndef SHADER_INTEROP_H
#define SHADER_INTEROP_H

// ───────────────────── 언어별 준비 ─────────────────────
#ifdef __cplusplus
#include <cstdint>
#include <cstddef>
#include <directxtk12/SimpleMath.h>
#define INTEROP_BEGIN namespace hlsl {
#define INTEROP_END   }
namespace hlsl
{
    using float2 = DirectX::SimpleMath::Vector2;
    using float3 = DirectX::SimpleMath::Vector3;
    using float4 = DirectX::SimpleMath::Vector4;
    using float4x4 = DirectX::SimpleMath::Matrix;
    using uint = uint32_t;
}
#else
// 행렬 패킹은 ShaderCompiler의 -Zpr 인자가 정한다 (C++ SimpleMath와 같은 행 우선)
//   다른 도구로 컴파일하면 -Zpr이 빠져 행렬이 조용히 전치되므로, 그런 경우 컴파일 에러로 막음
#ifndef ENGINE_SHADER_COMPILER
#error "Compile shaders through ShaderCompiler (requires -Zpr). See ShaderCompiler.cpp."
#endif
#define INTEROP_BEGIN
#define INTEROP_END
#endif
 
#define MAX_LIGHTS       3
#define NUM_DIR_LIGHTS   1
#define NUM_POINT_LIGHTS 1
#define NUM_SPOT_LIGHTS  1

#define SHADING_PBR   0u
#define SHADING_TOON  1u

#define IBL_LUT          0x1u    
#define IBL_MULTISCATTER 0x2u
#define IBL_DIFFUSE      0x4u
#define IBL_SPECULAR     0x8u

// ── 머티리얼 텍스처 슬롯 (RP_MaterialTex 테이블 순서 = space1의 t 번호) ──
#define MAT_SLOT_BASECOLOR 0
#define MAT_SLOT_NORMAL    1
#define MAT_SLOT_ORM       2
#define MAT_SLOT_EMISSIVE  3
#define MAT_SLOT_HEIGHT    4
#define MAT_SLOT_COUNT     5

// 텍스처 플래그: 비트 = 1 << 슬롯 (있는 텍스처 = 켜짐, 인스펙터에서 끌 수 있음)
#define MAT_TEX_BASECOLOR  0x01u
#define MAT_TEX_NORMAL     0x02u
#define MAT_TEX_ORM        0x04u
#define MAT_TEX_EMISSIVE   0x08u
#define MAT_TEX_HEIGHT     0x10u
#define MAT_TEX_ALL        0x1Fu
// 옵션 비트
#define MAT_ALPHA_MASK     0x100u        
#define MAT_POM            0x200u        
#define MAT_TESSELLATE     0x400u        
#define MAT_NORMAL_FLIP_Y  0x40000000u   // OpenGL 규약 노멀 맵
#define MAT_RIM_SMOOTHSTEP 0x80000000u

// 디버그 뷰 (FrameConstants::debugView)
#define DEBUG_VIEW_NONE      0
#define DEBUG_VIEW_NORMAL    1
#define DEBUG_VIEW_TANGENT   2
#define DEBUG_VIEW_UV        3
#define DEBUG_VIEW_BASECOLOR 4
#define DEBUG_VIEW_ROUGHNESS 5
#define DEBUG_VIEW_METALLIC  6
#define DEBUG_VIEW_AO        7

// ── 후처리 ──
#define TONEMAP_CLAMP          0
#define TONEMAP_ACES_NARKOWICZ 1
#define TONEMAP_ACES_FITTED    2
#define TONEMAP_AGX            3
#define TONEMAP_PBR_NEUTRAL    4

#define POST_FLAG_AUTO_EXPOSURE 0x1u
#define POST_FLAG_FALSE_COLOR   0x2u
#define POST_FLAG_HISTOGRAM     0x4u
#define POST_FLAG_KARIS         0x8u     // 블룸 첫 다운샘플: 반딧불(firefly) 억제

// ── 자동 노출 ──
#define HISTOGRAM_BINS        256        // = 히스토그램 CS의 스레드 그룹 크기 (16×16)
#define EXPOSURE_ADAPTED_LUM  0          // 노출 버퍼(float 배열)의 칸 배치
#define EXPOSURE_VALUE        1          //   톤매핑이 곱하는 노출
#define EXPOSURE_TARGET_LUM   2
#define EXPOSURE_ADAPTED_BIN  3          //   오버레이에 표시할 위치
#define EXPOSURE_HIST_OFFSET  4          //   정규화된 히스토그램 256칸
#define EXPOSURE_BUFFER_COUNT (EXPOSURE_HIST_OFFSET + HISTOGRAM_BINS)

#define DEBUG_VIEW_SHADOW 8

#define NUM_CASCADES 4
#define CASCADE_SIZE 2048
#define DEBUG_VIEW_CASCADES 9

INTEROP_BEGIN

struct Light                        // 48 B
{
    float3 strength;    float fallOffStart;
    float3 direction;   float fallOffEnd;
    float3 position;    float spotPower;
};

// b0: 프레임당 1번
struct FrameConstants               // 688 B
{
    float4x4 view;
    float4x4 proj;
    float4x4 viewProj;
    float3   eyeWorld;   uint iblFlags;
    Light    lights[MAX_LIGHTS];
    uint debugView; float tessMaxFactor; float tessMinDist; float tessMaxDist;
    // ── 방향광 그림자 ──
    float4x4 cascadeViewProj[NUM_CASCADES]; // 캐스케이드마다 월드 → 그림자 클립
    float4 cascadeSplits; // 각 캐스케이드의 끝 (카메라 뷰 공간 깊이)
    float4 cascadeTexelWorld; // 각 캐스케이드 텍셀 하나의 월드 크기
    float shadowBias; float shadowSlopeBias; float shadowNormalOffset; uint shadowPcfRadius;
    uint shadowEnabled; uint cascadeCount; float cascadeBlend; float _pad1;
};

// b1: 드로우마다
struct ObjectConstants              // 128 B
{
    float4x4 world;
    float4x4 worldInvTranspose;     // 노멀 변환용
};

// b2: 머티리얼마다
struct MaterialConstants            // 96 B
{
    float3 baseColor; float metallic;
    float3 emissive; float roughness;
    float ao; uint textureFlags; uint shadingModel; float rimStrength;
    float3 rimColor; float rimPower;
    float2 uvScale; float normalScale; float heightScale;
    float alphaCutoff; float pomMaxSteps; float _pad0; float _pad1;
};

// b3: 패스 파라미터 (루트 상수 8개 = 32 B)
struct PostConstants
{
    float2 invSize;        // 출력 대상의 1/해상도 (SV_Position → UV)
    float2 srcTexelSize;   // 입력 텍스처의 1/해상도 (필터 탭 간격)
    float  bloomParam;     // 블룸 업샘플: 필터 반경(텍셀) / 톤매핑: 블룸 세기
    float  exposure;       // 톤매핑: 수동 노출 (자동 노출이 꺼졌을 때)
    uint   tonemapper;     // TONEMAP_*
    uint   flags;          // POST_FLAG_*
};

// b4: 디버그 파라미터 (루트 상수 8개 = 32 B)
struct DebugConstants
{
    float3 tint; // 틴트 또는 와이어 프레임 색깔 
    float lineWidth; 
    float2 viewportSize; 
    uint objectId;
    float lineLength;
};

// 자동 노출 계산 셰이더 루트 상수 (12개 = 48 B)
struct ExposureConstants
{
    uint originX; uint originY; uint width; uint height;
    float minLogLum; float logLumRange; float lowPercent; float highPercent;
    float deltaTime; float exposureCompensation; float adaptSpeedUp; float adaptSpeedDown;
};

INTEROP_END

// ───────────────────── C++ 전용: 레이아웃 검증 + 기본값 ─────────────────────
#ifdef __cplusplus
namespace hlsl
{
    static_assert(sizeof(Light) == 48, "Light layout mismatch with HLSL");
    static_assert(offsetof(FrameConstants, eyeWorld) == 192, "FrameConstants layout");
    static_assert(offsetof(FrameConstants, lights) == 208, "lights 배열은 16B 경계에서 시작해야 함");
    static_assert(sizeof(FrameConstants) == 688, "FrameConstants layout");
    static_assert(offsetof(FrameConstants, cascadeViewProj) == 368, "FrameConstants layout");
    static_assert(offsetof(FrameConstants, cascadeSplits) == 624, "FrameConstants layout");
    static_assert(sizeof(ObjectConstants) == 128, "ObjectConstants layout");
    static_assert(sizeof(MaterialConstants) == 96, "MaterialConstants layout");
    static_assert(offsetof(MaterialConstants, emissive) == 16, "MaterialConstants layout");
    static_assert(offsetof(MaterialConstants, ao) == 32, "MaterialConstants layout");
    static_assert(offsetof(MaterialConstants, rimColor) == 48, "MaterialConstants layout");
    static_assert(offsetof(MaterialConstants, uvScale) == 64, "MaterialConstants layout");
    static_assert(offsetof(MaterialConstants, alphaCutoff) == 80, "MaterialConstants layout");
    static_assert(sizeof(PostConstants) == 32, "PostConstants: 루트 상수 8개");
    static_assert(sizeof(ExposureConstants) == 48, "ExposureConstants: 루트 상수 12개");
    static_assert(sizeof(DebugConstants) == 32, "DebugConstants: 루트 상수 8개");
    static_assert(offsetof(DebugConstants, objectId) == 24, "IdPass 루트 상수 오프셋");
    static_assert(MAT_TEX_HEIGHT == (1u << MAT_SLOT_HEIGHT) && MAT_TEX_ALL == ((1u << MAT_SLOT_COUNT) - 1),
        "텍스처 플래그 비트 = 1 << 슬롯");

    // HLSL은 기본값(= 1.0f 같은 멤버 초기화)을 못 쓰므로 C++ 함수로 제공
    inline Light DefaultLight()
    {
        Light l{};
        l.strength = float3(1.0f);  l.fallOffStart = 0.0f;
        l.direction = float3(0.0f, 0.0f, 1.0f);  l.fallOffEnd = 10.0f;
        l.position = float3(0.0f, 0.0f, -2.0f); l.spotPower = 1.0f;
        return l;
    }

    inline MaterialConstants DefaultMaterial()
    {
        MaterialConstants m{};
        m.baseColor = float3(0.8f);
        m.metallic = 0.0f;
        m.emissive = float3(0.0f);
        m.roughness = 0.5f;
        m.ao = 1.0f;
        m.textureFlags = 0;
        m.shadingModel = SHADING_PBR;
        m.rimStrength = 0.0f;
        m.rimColor = float3(1.0f);
        m.rimPower = 3.0f;
        m.uvScale = float2(1.0f);
        m.normalScale = 1.0f;
        m.heightScale = 0.04f;
        m.alphaCutoff = 0.5f;
        m.pomMaxSteps = 32.0f;
        return m;
    }

 
    inline ObjectConstants MakeObjectConstants(const float4x4& world)
    {
        ObjectConstants o;
        o.world = world;
        o.worldInvTranspose = world.Invert().Transpose();
        return o;
    }
    
}
#endif

#endif // SHADER_INTEROP_H