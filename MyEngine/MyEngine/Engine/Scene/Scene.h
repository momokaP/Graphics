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
	int   cascadeCount = 4;
	float maxDistance = 30.0f;     // 그림자를 그리는 최대 거리 (카메라 far와 별개)
	float splitLambda = 0.7f;      // 0 = 균등, 1 = 로그
	float casterPadding = 10.0f;   // 구의 빛 쪽 앞으로 캐스터를 담을 여유 (m)
	float cascadeBlend = 0.1f;     // 각 캐스케이드 끝 10%에서 다음 것과 섞음
	bool  texelSnap = true;        // 망가뜨리기용 스위치
	float bias = 0.5f;             // 아래 셋은 텍셀 단위
	float slopeBias = 1.0f;
	float normalOffset = 1.0f;
	int   pcfRadius = 1;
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