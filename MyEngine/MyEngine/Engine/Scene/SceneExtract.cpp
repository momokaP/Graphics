#include "stdafx.h"
#include "Scene/SceneExtract.h"
#include "Scene/Scene.h"
#include "Assets/AssetManager.h"
#include "Renderer/RenderScene.h"

using DirectX::SimpleMath::Matrix;

void ExtractRenderScene(const Scene& scene, const AssetManager& assets, const SceneView& view, RenderScene& out)
{
	// ── 프레임 상수: 카메라 ──
	const Matrix v = scene.camera.View();
	const Matrix p = scene.camera.Proj(view.perspective);
	out.frame.view = v;
	out.frame.proj = p;
	out.frame.viewProj = v * p;
	out.frame.eyeWorld = scene.camera.Position();
	out.frame.iblFlags = view.iblFlags;

	// ── 프레임 상수: 조명 (선택한 1개만 켬) ──
	hlsl::Light off = hlsl::DefaultLight();
	off.strength = hlsl::float3(0.0f);
	for (size_t i = 0; i < std::size(out.frame.lights); ++i)
		out.frame.lights[i] = (i == size_t(scene.lightType)) ? scene.light : off;

	// ── Draw 목록 ──
	out.draws.clear();
	for (size_t i = 0; i<scene.entities.size(); ++i)
	{
		const Entity& e = scene.entities[i];
		if (!e.visible || !e.mesh.IsValid()) continue;
		// (나중에 프러스텀 컬링이 들어갈 자리)

		const Mesh& mesh = assets.GetMesh(e.mesh);
		const Material& mat = assets.GetMaterial(e.material);

		DrawItem d;
		d.vertexBuffer = &mesh.vb;
		d.indexBuffer = &mesh.ib;
		d.object = hlsl::MakeObjectConstants(e.transform.World());
		d.material = mat.params;
		d.materialTable = mat.table.gpu;
		d.entityId = uint32_t(i) + 1;
		out.draws.push_back(d);
	}

	// ── 환경 ──
	out.envMap = &assets.GetTexture(scene.environment.envMap);
	out.irradianceMap = &assets.GetTexture(scene.environment.irradianceMap);
	out.specularMap = &assets.GetTexture(scene.environment.specularMap);

	// ── 후처리 (씬 설정 → 렌더러 설정) ──
	out.post.autoExposure = scene.post.autoExposure;
	out.post.exposure = scene.post.exposure;
	out.post.exposureCompensation = scene.post.exposureCompensation;
	out.post.minLogLum = scene.post.minLogLum;
	out.post.maxLogLum = scene.post.maxLogLum;
	out.post.lowPercent = scene.post.lowPercent;
	out.post.highPercent = scene.post.highPercent;
	out.post.adaptSpeedUp = scene.post.adaptSpeedUp;
	out.post.adaptSpeedDown = scene.post.adaptSpeedDown;
	out.post.bloomStrength = scene.post.bloomStrength;
	out.post.bloomRadius = scene.post.bloomRadius;
	out.post.bloomMips = scene.post.bloomMips;
	out.post.tonemapper = scene.post.tonemapper;
	
	out.post.deltaTime = view.deltaTime;
	out.post.showFalseColor = view.showFalseColor;
	out.post.showHistogram = view.showHistogram;

	// ── 뷰 ──
	out.viewport = view.viewport;
	out.scissor = view.scissor;
	out.showWireFrame = view.wireframe;
	out.tint = view.wireColor;
	out.pickRequested = view.pickRequested;
	out.pickX = view.pickX;
	out.pickY = view.pickY;
	out.showNormals = view.showNormals;
	out.normalLength = view.normalLength;
	out.normalWidth = view.normalWidth;
	out.normalBrightness = view.normalBrightness;

	out.frame.debugView = view.debugView;
	out.frame.tessMaxFactor = view.tessMaxFactor;
	out.frame.tessMinDist = view.tessMinDist;
	out.frame.tessMaxDist = view.tessMaxDist;

	{
		using namespace DirectX;
		using namespace DirectX::SimpleMath;
		const ShadowSettings& sh = scene.shadow;
		Vector3 dir = scene.light.direction;
		dir.Normalize();
		const float R = sh.extent;
		const Vector3 up = (fabs(dir.y) > 0.99f) ? Vector3::UnitZ : Vector3::UnitY;
		const Matrix lightView = XMMatrixLookToLH(sh.center - dir * (2.0f * R), dir, up);
		const Matrix lightProj = XMMatrixOrthographicLH(2.0f * R, 2.0f * R, 0.0f, 4.0f * R);
		
		out.frame.lightViewProj = lightView * lightProj;
		out.frame.shadowBias = sh.bias;
		out.frame.shadowSlopeBias = sh.slopeBias;
		out.frame.shadowNormalOffset = sh.normalOffset;
		out.frame.shadowTexelWorld = 2.0f * R / SHADOW_MAP_SIZE; // 텍셀 하나의 월드 크기
		out.frame.shadowPcfRadius = uint32_t(sh.pcfRadius);
		out.frame.shadowEnabled = (sh.enabled && scene.lightType == 0) ? 1u : 0u;
	}
}
