#pragma once
#include <string>
#include <vector>
#include "Scene/Transform.h"
#include "Scene/Camera.h"
#include "Shaders/ShaderInterop.h"
#include "Assets/AssetHandle.h"

struct Entity
{
	std::string name;
	Transform transform;
	MeshHandle mesh;
	MaterialHandle material;
	bool visible = true;
};

struct Environment
{
	TextureHandle envMap, irradianceMap, specularMap;
};

struct PostProcess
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
};

struct ShadowSettings
{
	bool  enabled = true;
	DirectX::SimpleMath::Vector3 center{ 0.0f, 0.0f, 1.0f };   // 그림자를 덮을 영역의 중심
	float extent = 5.0f;          // 중심에서 각 방향 반경 (m)
	float bias = 0.0005f;         // 깊이 단위 (0~1 = 0~4×extent)
	float slopeBias = 0.0005f;
	float normalOffset = 1.5f;    // 그림자 맵 텍셀 단위
	int   pcfRadius = 1;          // 0 = 하드웨어 2×2만, 1 = 3×3, 2 = 5×5
};

struct Scene
{
	std::vector<Entity> entities;
	Camera camera;
	int lightType = 0; // 0 Directional, 1 Point, 2 Spot
	hlsl::Light light = hlsl::DefaultLight();

	Environment environment;
	PostProcess post;
	ShadowSettings shadow;

	size_t Add(std::string name, MeshHandle mesh, MaterialHandle material, const Transform& t = {})
	{
		entities.push_back({ std::move(name), t, mesh, material, true });
		return entities.size() - 1;
	}
};