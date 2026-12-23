#include "stdafx.h"
#include "Scene/SceneExtract.h"
#include "Scene/Scene.h"
#include "Assets/AssetManager.h"
#include "Renderer/RenderScene.h"
#include "Scene/Culling.h"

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
	const Frustum camFrustum = Frustum::FromViewProj(out.frame.viewProj);
	out.draws.clear();
	out.cameraDraws.clear();
	for (size_t i = 0; i<scene.entities.size(); ++i)
	{
		const Entity& e = scene.entities[i];
		if (!e.visible || !e.mesh.IsValid()) continue;

		const Mesh& mesh = assets.GetMesh(e.mesh);
		const Material& mat = assets.GetMaterial(e.material);
		const Matrix world = e.transform.World();

		DrawItem d;
		d.vertexBuffer = &mesh.vb;
		d.indexBuffer = &mesh.ib;
		d.material = mat.params;
		d.materialTable = mat.table.gpu;
		d.entityId = uint32_t(i) + 1;
		d.object = hlsl::MakeObjectConstants(world);
		mesh.localBounds.Transform(d.worldBounds, world);

		const uint32_t index = uint32_t(out.draws.size());
		out.draws.push_back(d);
		if (!view.frustumCulling || camFrustum.Intersects(d.worldBounds))
			out.cameraDraws.push_back(index);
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
		const Camera& cam = scene.camera;
		const int count = std::clamp(sh.cascadeCount, 1, NUM_CASCADES);
		
		// 1) 분할: 로그와 균등의 혼합
		const float n = cam.Near(), f = (std::min)(sh.maxDistance, cam.Far());
		float splits[NUM_CASCADES + 1] = { n };
		for (int i = 1; i <= count; ++i)
		{
			const float t = float(i) / count;
			splits[i] = sh.splitLambda * (n * powf(f / n, t)) + (1.0f - sh.splitLambda) * (n + (f - n) * t);
		}

		// 빛 뷰: 원점 기준 회전만 (위치는 투영의 오프셋으로 처리 → 텍셀 스냅이 쉬움)
		Vector3 L = scene.light.direction; L.Normalize();
		const Vector3 up = (fabsf(L.y) > 0.99f) ? Vector3::UnitZ : Vector3::UnitY;
		const Matrix lightView = XMMatrixLookToLH(Vector3::Zero, L, up);

		const Matrix invCamView = cam.View().Invert();
		const float tanY = tanf(XMConvertToRadians(cam.FovY()) * 0.5f);
		const float tanX = tanY * cam.Aspect();

		for (int c = 0; c < NUM_CASCADES; ++c)
		{
			out.cascadeDraws[c].clear();
			if (c >= count) { (&out.frame.cascadeSplits.x)[c] = FLT_MAX; continue; }

			// 2) 절두체 조각의 꼭짓점 8개 (뷰 공간 → 월드)
			const float zn = splits[c], zf = splits[c + 1];
			Vector3 corners[8];
			int k = 0;
			for (float z : {zn, zf})
				for (float sy : {-1.0f, 1.0f})
					for (float sx : {-1.0f, 1.0f})
						corners[k++] = Vector3::Transform(Vector3(sx * tanX * z, sy * tanY * z, z), invCamView);

			// 3) 경계 구: 반지름을 1/16 m 단위로 올려 회전해도 크기 고정
			Vector3 center = Vector3::Zero;
			for (const Vector3& p : corners) center += p;
			center /= 8.0f;
			float radius = 0.0f;
			for (const Vector3& p : corners) radius = (std::max)(radius, Vector3::Distance(p, center));
			radius = ceilf(radius * 16.0f) / 16.0f;

			// 4) 빛 공간 중심 + 텍셀 스냅
			const float texel = 2.0f * radius / CASCADE_SIZE;
			Vector3 cLS = Vector3::Transform(center, lightView);
			if (sh.texelSnap)
			{
				cLS.x = floorf(cLS.x / texel) * texel;
				cLS.y = floorf(cLS.y / texel) * texel;
			}

			// 5) 직교 투영: x,y는 구를 덮고, 깊이는 구 + 빛 쪽 여유 (그 앞은 팬케이킹)
			const Matrix proj = XMMatrixOrthographicOffCenterLH(
				cLS.x - radius, cLS.x + radius, cLS.y - radius, cLS.y + radius,
				cLS.z - radius - sh.casterPadding, cLS.z + radius);
			const Matrix vp = lightView * proj;

			out.frame.cascadeViewProj[c] = vp;
			(&out.frame.cascadeSplits.x)[c] = zf;
			(&out.frame.cascadeTexelWorld.x)[c] = texel;

			// 6) 광원 뷰 추출: 이 캐스케이드 상자에 걸치는 캐스터 (가까운 평면은 무시)
			const Frustum lf = Frustum::FromViewProj(vp);
			for (uint32_t i = 0; i < uint32_t(out.draws.size()); ++i)
				if (!view.frustumCulling || lf.Intersects(out.draws[i].worldBounds, false))
					out.cascadeDraws[c].push_back(i);
		}

		out.frame.shadowBias = sh.bias;
		out.frame.shadowSlopeBias = sh.slopeBias;
		out.frame.shadowNormalOffset = sh.normalOffset;
		out.frame.shadowPcfRadius = uint32_t(sh.pcfRadius);
		out.frame.cascadeCount = uint32_t(count);
		out.frame.cascadeBlend = sh.cascadeBlend;
		out.frame.shadowEnabled = (sh.enabled && scene.lightType == 0 && view.perspective) ? 1u : 0u;
	}
}
