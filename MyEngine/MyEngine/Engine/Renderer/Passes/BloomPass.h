#pragma once
#include <wrl.h>
#include "Renderer/RenderPass.h"
#include "RHI/Texture.h"

class BloomPass : public RenderPass
{
public:
    static constexpr int kMaxMips = 6;

    const wchar_t* Name() const override { return L"Bloom"; }
    void Init(const RenderInitContext& ctx) override {}
    bool CreatePipelines(const RenderInitContext& ctx) override;
    void Resize(const RenderInitContext& ctx, UINT width, UINT height) override;
    void Execute(RenderContext& ctx) override;

    const Texture& Output() const { return m_mips[0]; }   // 업샘플이 모두 누적된 절반 해상도 결과

private:
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_downPso, m_upPso;
    Texture m_mips[kMaxMips];
    UINT m_w[kMaxMips] = {}, m_h[kMaxMips] = {};
};