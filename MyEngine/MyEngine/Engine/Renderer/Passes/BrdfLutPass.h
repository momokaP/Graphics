#pragma once
#include <wrl.h>
#include "Renderer/RenderPass.h"
#include "RHI/Texture.h"

class BrdfLutPass : public RenderPass
{
public:
	static constexpr UINT kSize = 512;
	static constexpr DXGI_FORMAT kFormat = DXGI_FORMAT_R16G16_FLOAT;

	const wchar_t* Name() const override { return L"BrdfLut"; }
	void Init(const RenderInitContext& ctx) override;
	bool CreatePipelines(const RenderInitContext& ctx) override;
	void Execute(RenderContext& ctx) override;

	bool NeedsUpdate() const { return m_dirty; }
	void Invalidate() { m_dirty = true; }
	const Texture& Lut() const { return m_lut; }

private:
	Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSig;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pso;
	Texture m_lut;
	bool m_dirty = true;
};