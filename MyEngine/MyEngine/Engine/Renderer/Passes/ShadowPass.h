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
	Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pso, m_maskedPso, m_tessPso;
	Texture m_shadowMap;
};