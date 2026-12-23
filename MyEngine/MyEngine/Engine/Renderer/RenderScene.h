#pragma once
#include <vector>
#include <d3d12.h>
#include "Shaders/ShaderInterop.h"

class GpuBuffer;
class Texture;

// 드로우 1번에 필요한 것
struct DrawItem
{
    const GpuBuffer* vertexBuffer = nullptr;
    const GpuBuffer* indexBuffer = nullptr;
    hlsl::ObjectConstants object{};
    hlsl::MaterialConstants material{};
    uint32_t entityId = 0; // 피킹용: Scene 엔티티 인덱스 + 1 (0 = 없음)
    D3D12_GPU_DESCRIPTOR_HANDLE materialTable{};
    DirectX::BoundingBox worldBounds;  // 컬링용 (Mesh::localBounds를 월드로)
};

inline bool IsTessellated(const DrawItem& d) { return (d.material.textureFlags & MAT_TESSELLATE) != 0; }

struct PostSettings
{
    // 노출
    bool  autoExposure = true;
    float exposure = 1.0f;               // 수동 모드
    float exposureCompensation = 0.0f;   // EV (자동 모드 보정)
    float minLogLum = -8.0f, maxLogLum = 4.0f;
    float lowPercent = 0.5f, highPercent = 0.95f;
    float adaptSpeedUp = 3.0f, adaptSpeedDown = 1.0f;
    // 블룸
    float bloomStrength = 0.04f;
    float bloomRadius = 1.0f;
    int   bloomMips = 6;
    // 톤매핑
    int   tonemapper = TONEMAP_ACES_FITTED;

    float deltaTime = 0.016f;
    bool showFalseColor = false;
    bool showHistogram = false;
};

// 렌더러가 한 프레임을 그리는 데 필요한 모든 입력 (앱이 매 프레임 채움)
struct RenderScene
{
    hlsl::FrameConstants    frame{};
    std::vector<DrawItem>   draws;
    std::vector<uint32_t> cameraDraws;
    std::vector<uint32_t> cascadeDraws[NUM_CASCADES];

    const Texture* envMap = nullptr;
    const Texture* irradianceMap = nullptr;
    const Texture* specularMap = nullptr;

    PostSettings post;

    D3D12_VIEWPORT viewport{};   // 씬이 그려질 화면 영역 (GUI 패널 제외)
    D3D12_RECT     scissor{};

    bool showWireFrame = false;
    hlsl::float3 tint;

    // 피킹 요청 (요청한 프레임에만 IdPass 실행)
    bool pickRequested = false;
    uint32_t pickX = 0, pickY = 0; // 창 클라이언트 픽셀

    bool showNormals = false;
    float normalLength = 0.05f;
    float normalWidth = 2.0f;
    float normalBrightness = 2.0f;
};