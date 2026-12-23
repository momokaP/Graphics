#include "stdafx.h"
#include "Sandbox/SandboxApp.h"

#include <filesystem>
#include <directxtk12/ResourceUploadBatch.h>

#include "GeometryGenerator.h"
#include "Paths.h"

SandboxApp::SandboxApp(UINT width, UINT height, std::wstring name) :
	DXSample(width, height, name)
{
	m_viewport    = CD3DX12_VIEWPORT(0.0f, 0.0f, float(width), float(height));
	m_scissorRect = CD3DX12_RECT(0, 0, LONG(width), LONG(height));
	m_sceneAspect = float(width) / float(height);
}

// ════════════════════════════ 초기화 / 종료 ════════════════════════════

void SandboxApp::OnInit()
{
	Paths::Init();

	Renderer::Desc desc;
	desc.hwnd    = Win32Application::GetHwnd();
	desc.width   = m_width;
	desc.height  = m_height;
	desc.useWarp = m_useWarpDevice;
	m_renderer.Init(desc);           // 디바이스, 힙, 스왑체인, 루트 시그니처, 패스, 렌더 타깃

	LoadAssets();
	InitGUI();
}

void SandboxApp::LoadAssets()
{
	m_assets.Init(m_renderer.Device(), &m_renderer.SrvHeap());

	MeshHandle box, sphere, ground;
	TextureHandle rockBase, rockNormal, rockOrm, rockHeight;

	m_renderer.UploadResources([&](DirectX::ResourceUploadBatch& up)
		{
			m_assets.SetDefaultTexture(m_assets.LoadTexture(up, Paths::Asset(L"Textures/kotone.png"), true));

			box = m_assets.CreateMesh(up, GeometryGenerator::MakeBox(), L"Box");
			sphere = m_assets.CreateMesh(up, GeometryGenerator::MakeSphere(1.0f, 32, 16), L"Sphere");
			ground = m_assets.CreateMesh(up, GeometryGenerator::MakeGrid(16), L"Ground");

			const auto ibl = Paths::Asset(L"DayEnvironmentHDRI057Brdf");
			m_scene.environment.envMap = m_assets.LoadTexture(up, ibl / L"DayEnvironmentHDRI057EnvHDR.dds", false);
			m_scene.environment.irradianceMap = m_assets.LoadTexture(up, ibl / L"DayEnvironmentHDRI057DiffuseHDR.dds", false);
			m_scene.environment.specularMap = m_assets.LoadTexture(up, ibl / L"DayEnvironmentHDRI057SpecularHDR.dds", false);
		
			const auto pbr = Paths::Asset(L"Textures/PBR/dry_river_pebbles");
			rockBase = m_assets.LoadTexture(up, pbr / L"dry_river_pebbles_diff_4k.jpg", true);   // sRGB
			rockNormal = m_assets.LoadTexture(up, pbr / L"dry_river_pebbles_nor_dx_4k.jpg", false);  // 선형
			rockOrm = m_assets.LoadTexture(up, pbr / L"dry_river_pebbles_arm_4k.jpg", false);
			rockHeight = m_assets.LoadTexture(up, pbr / L"dry_river_pebbles_disp_4k.png", false);
		});
	m_assets.FinalizeUploads();      // 업로드가 끝난 뒤 SRV 생성

	Material  texturedMat{ "Textured" };
	texturedMat.params.baseColor = Vector3(1.0f);
	texturedMat.params.roughness = 0.6f;
	texturedMat.textures[MAT_SLOT_BASECOLOR] = m_assets.DefaultTexture();
	texturedMat.textures[MAT_SLOT_EMISSIVE] = m_assets.DefaultTexture();
	const MaterialHandle textured = m_assets.CreateMaterial(texturedMat);

	Material shinyMat{ "Gold" };                          // "Shiny" → 금속 예시
	shinyMat.params.baseColor = Vector3(1.0f, 0.71f, 0.29f);   // 금의 F0
	shinyMat.params.metallic = 1.0f;
	shinyMat.params.roughness = 0.25f;
	const MaterialHandle shiny = m_assets.CreateMaterial(shinyMat);

	Material matteMat{ "Matte" };
	matteMat.params.baseColor = Vector3(0.5f);
	matteMat.params.roughness = 0.9f;
	const MaterialHandle matte = m_assets.CreateMaterial(matteMat);

	Material rock{ "Rock" };
	rock.textures[MAT_SLOT_BASECOLOR] = rockBase;
	rock.textures[MAT_SLOT_NORMAL] = rockNormal;
	rock.textures[MAT_SLOT_ORM] = rockOrm;
	rock.textures[MAT_SLOT_HEIGHT] = rockHeight;
	rock.params.baseColor = Vector3(1.0f);
	rock.params.roughness = 1.0f;
	rock.params.uvScale = Vector2(20.0f);
	const MaterialHandle rockMat = m_assets.CreateMaterial(rock);

	Transform tBox;
	tBox.position = { -0.8f, 0.0f, 0.0f };
	tBox.scale = Vector3(0.4f);
	m_scene.Add("Box", box, textured, tBox);

	Transform tSphere;
	tSphere.position = { 0.8f, 0.0f, 0.0f };
	tSphere.scale = Vector3(0.4f);
	m_scene.Add("Sphere", sphere, shiny, tSphere);

	Transform tSpherePbr;
	tSpherePbr.position = { 1.6f, 0.0f, 0.0f };
	tSpherePbr.scale = Vector3(0.4f);
	m_scene.Add("Sphere pbr", sphere, rockMat, tSpherePbr);

	Transform tGround;
	tGround.position = { 0.0f, -0.5f, 0.0f };
	tGround.rotation = Quaternion::CreateFromAxisAngle(Vector3::UnitX, DirectX::XM_PIDIV2);  // X축 90도
	tGround.scale = Vector3(20.0f);
	m_scene.Add("Ground", ground, rockMat, tGround);
	// MakeSquare가 XY 평면이면 X축 90도로 눕힘. 방향이 반대면 -XM_PIDIV2

	constexpr bool kSpawnPbrGrid = true;
	if (kSpawnPbrGrid)
	{
		for (int row = 0; row < 2; ++row)              // 0: 비금속, 1: 금속
			for (int col = 0; col < 7; ++col)
			{
				Material m{ "PBR " + std::to_string(row) + "-" + std::to_string(col) };
				m.params.baseColor = (row == 0) ? Vector3(0.8f, 0.1f, 0.1f) : Vector3(1.0f, 0.71f, 0.29f);
				m.params.metallic = float(row);
				m.params.roughness = float(col) / 6.0f;   // 0, 1/6, ..., 1 (셰이더가 0.045로 하한)

				Transform t;
				t.position = { -1.8f + col * 0.6f, 1.2f - row * 0.6f, 2.0f };
				t.scale = Vector3(0.25f);
				m_scene.Add(m.name, sphere, m_assets.CreateMaterial(m), t);
			}
	}

	constexpr bool kSpawnStressGrid = true;
	if (kSpawnStressGrid)
		for (int z = 0; z < 20; ++z)
			for (int x = 0; x < 20; ++x)
			{
				Transform t;
				t.position = { -15.0f + x * 1.5f, -0.35f, -5.0f + z * 1.5f };
				t.scale = Vector3(0.15f);
				m_scene.Add("Crate", box, matte, t);
			}
}

void SandboxApp::InitGUI()
{
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGui::StyleColorsDark();
	ImGui_ImplWin32_Init(Win32Application::GetHwnd());   // 플랫폼(창) 쪽은 앱
	m_renderer.InitUI();                                 // DX12 쪽은 Renderer(UIPass)
}

void SandboxApp::OnDestroy()
{
	m_renderer.Shutdown();           // GPU 대기 + DX12 UI 백엔드 + 디바이스 정리
	ImGui_ImplWin32_Shutdown();      // 그다음 플랫폼 쪽
	ImGui::DestroyContext();
}

// ════════════════════════════ 프레임 ════════════════════════════

void SandboxApp::OnUpdate(float dt)
{
	using namespace DirectX;

	m_view.deltaTime = dt;

	// ── 프레임 상수: 카메라 ──
	CameraInput in;
	const ImGuiIO& io = ImGui::GetIO();
	const bool flying = !io.WantCaptureMouse && ImGui::IsMouseDown(ImGuiMouseButton_Right);
	if (flying)
	{
		in.look = true;
		in.mouseDx = io.MouseDelta.x;
		in.mouseDy = io.MouseDelta.y;
		in.forward = float(ImGui::IsKeyDown(ImGuiKey_W)) - float(ImGui::IsKeyDown(ImGuiKey_S));
		in.right = float(ImGui::IsKeyDown(ImGuiKey_D)) - float(ImGui::IsKeyDown(ImGuiKey_A));
		in.up = float(ImGui::IsKeyDown(ImGuiKey_E)) - float(ImGui::IsKeyDown(ImGuiKey_Q));
		in.fast = io.KeyShift;
	}
	m_scene.camera.SetAspect(m_sceneAspect);
	m_scene.camera.Update(dt, in);
	
	m_view.viewport = m_viewport;
	m_view.scissor = m_scissorRect;
	ExtractRenderScene(m_scene, m_assets, m_view, m_renderScene);
}

void SandboxApp::OnRender()
{
	m_renderer.Render(m_renderScene);
}

// ════════════════════════════ 창 / GUI ════════════════════════════

void SandboxApp::OnSizeChanged(UINT width, UINT height, bool minimized)
{
	if (!m_renderer.IsInitialized() || minimized || width == 0 || height == 0)
		return;

	m_renderer.Resize(width, height);     // GPU 대기 + 스왑체인 + 렌더 타깃
	UpdateForSizeChange(width, height);   // m_width, m_height
	UpdateSceneViewport();
}

void SandboxApp::UpdateSceneViewport()
{
	float sceneWidth = float(m_width) - float(m_guiWidth);
	if (sceneWidth < 1.0f || m_height == 0)
		return;   // GUI가 창 전체를 덮거나 최소화된 경우

	m_viewport    = CD3DX12_VIEWPORT(float(m_guiWidth), 0.0f, sceneWidth, float(m_height));
	m_scissorRect = CD3DX12_RECT(m_guiWidth, 0, LONG(m_width), LONG(m_height));
	m_sceneAspect = sceneWidth / float(m_height);
}

void SandboxApp::UpdateGUI()
{
	ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "SandboxApp (Renderer)");

	EditorContext ctx{ m_scene, m_assets, m_view, m_renderer, m_renderScene };
	m_editor.Draw(ctx);

	// 패널 폭이 바뀌면 씬 뷰포트 재계산 (앱의 일: 창 레이아웃)
	int newWidth = int(ImGui::GetWindowWidth());
	if (newWidth != m_guiWidth)
	{
		m_guiWidth = newWidth;
		UpdateSceneViewport();   // OnUpdate 전에 aspect까지 확정
	}
}
