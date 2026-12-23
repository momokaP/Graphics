#pragma once
#include <wrl.h>
#include "Renderer/RenderPass.h"
#include "RHI/Texture.h"

class ShadowPass : public RenderPass
{
public:
	const wchar_t* Name() const override { return L"Shadow"; }
	void Init(const RenderInitContext& ctx) override;
	bool CreatePipelines(const RenderInitContext& ctx) override;
	void Execute(RenderContext& ctx) override;

	const Texture& ShadowMap() const { return m_shadowMap; }

private:
	// list에 담긴 인덱스의 드로우만 그림. PSO(불투명/마스크/테셀)는 드로우마다 고르고, 끝에 토폴로지 복원
	void DrawList(ID3D12GraphicsCommandList* cmd, RenderContext& ctx, const std::vector<uint32_t>& list);

	Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pso, m_maskedPso, m_tessPso;
	Texture m_shadowMap;
};