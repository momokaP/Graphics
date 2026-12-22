#include "stdafx.h"
#include "Renderer/Passes/BloomPass.h"
#include <algorithm>
#include "Renderer/RenderTypes.h"
#include "Renderer/RenderScene.h"
#include "RHI/PipelineBuilder.h"
#include "RHI/LinearUploadAllocator.h"
#include "RHI/Texture.h"
#include "RHI/GpuBuffer.h"
#include "DXSampleHelper.h"     // LoadShader, ThrowIfFailed
#include "Paths.h"
#include "Vertex.h"
#include "Engine/RHI/ShaderCompiler.h"
#include "Renderer/GpuMarker.h"

bool BloomPass::CreatePipelines(const RenderInitContext& ctx)
{
    ShaderResult vs = ctx.shaders->Compile({ L"FullscreenVS.hlsl", ShaderTarget::VS });
    ShaderResult down = ctx.shaders->Compile({ L"BloomDownPS.hlsl",  ShaderTarget::PS });
    ShaderResult up = ctx.shaders->Compile({ L"BloomUpPS.hlsl",  ShaderTarget::PS });
    if (!vs.ok || !down.ok || !up.ok)
        return false;

    auto newDown = PipelineBuilder(ctx.rootSignature).VS(vs.bytecode).PS(down.bytecode)
        .RenderTarget(kHdrFormat).Cull(D3D12_CULL_MODE_NONE).DepthTest(false)
        .TryBuild(ctx.device, L"Bloom Down PSO");
    auto newUp = PipelineBuilder(ctx.rootSignature).VS(vs.bytecode).PS(up.bytecode)
        .RenderTarget(kHdrFormat).Cull(D3D12_CULL_MODE_NONE).DepthTest(false)
        .AdditiveBlend() // 위 밉의 다운샘플 결과에 누적
        .TryBuild(ctx.device, L"Bloom Up PSO");

    if (!newDown || !newUp)
    {
        ctx.shaders->ReportError(PsoErrorKey(), "CreateGraphicsPipelineState failed (see D3D12 debug output)");
        return false;
    }

    ReplacePso(ctx, m_downPso, std::move(newDown));
    ReplacePso(ctx, m_upPso, std::move(newUp));

    return true;
}

void BloomPass::Resize(const RenderInitContext& ctx, UINT width, UINT height)
{
    static const float kBlack[4] = { 0, 0, 0, 1 };
    UINT w = width, h = height;
    for (int i = 0; i < kMaxMips; ++i)
    {
        w = (std::max)(1u, w / 2);
        h = (std::max)(1u, h / 2);
        m_w[i] = w;
        m_h[i] = h;
        wchar_t name[32];
        swprintf_s(name, L"Bloom Mip%d", i);
        m_mips[i].CreateRenderTarget(ctx.device, *ctx.rtvHeap, *ctx.srvHeap, w, h, kHdrFormat, kBlack, name);
    }
}

void BloomPass::Execute(RenderContext& ctx)
{
    ID3D12GraphicsCommandList* cmd = ctx.cmd;
    const PostSettings& s = ctx.scene->post;
    const int mips = std::clamp(s.bloomMips, 1, kMaxMips);

    hlsl::PostConstants pc{};
    auto draw = [&](ID3D12PipelineState* pso, int dst, const Texture& src, UINT srcW, UINT srcH)
        {
            CD3DX12_VIEWPORT vp(0.0f, 0.0f, float(m_w[dst]), float(m_h[dst]));
            CD3DX12_RECT     rect(0, 0, LONG(m_w[dst]), LONG(m_h[dst]));
            cmd->RSSetViewports(1, &vp);
            cmd->RSSetScissorRects(1, &rect);
            pc.invSize = DirectX::SimpleMath::Vector2(1.0f / m_w[dst], 1.0f / m_h[dst]);
            pc.srcTexelSize = DirectX::SimpleMath::Vector2(1.0f / srcW, 1.0f / srcH);

            m_mips[dst].Transition(cmd, D3D12_RESOURCE_STATE_RENDER_TARGET);
            cmd->OMSetRenderTargets(1, &m_mips[dst].rtv.cpu, FALSE, nullptr);
            cmd->SetPipelineState(pso);
            cmd->SetGraphicsRoot32BitConstants(RP_PassConstants, kPostConstantCount, &pc, 0);
            cmd->SetGraphicsRootDescriptorTable(RP_Tex0, src.srv.gpu);
            cmd->DrawInstanced(3, 1, 0, 0);
            m_mips[dst].Transition(cmd, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        };
    {
        GpuScope scope(cmd, ctx.profiler, L"Down");
        pc.flags = POST_FLAG_KARIS;
        draw(m_downPso.Get(), 0, *ctx.targets->sceneColor, ctx.targets->width, ctx.targets->height);
        pc.flags = 0;
        for (int i = 1; i < mips; ++i)
            draw(m_downPso.Get(), i, m_mips[i - 1], m_w[i - 1], m_h[i - 1]);
    }
    {
        GpuScope scope(cmd, ctx.profiler, L"Up");
        pc.bloomParam = s.bloomRadius;
        for (int i = mips - 1; i > 0; --i)
            draw(m_upPso.Get(), i - 1, m_mips[i], m_w[i], m_h[i]);
    }
}