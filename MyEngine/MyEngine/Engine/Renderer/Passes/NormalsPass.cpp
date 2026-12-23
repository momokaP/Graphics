#include "stdafx.h"
#include "Renderer/Passes/NormalsPass.h"
#include "Renderer/RenderTypes.h"
#include "Renderer/RenderScene.h"
#include "RHI/PipelineBuilder.h"
#include "RHI/LinearUploadAllocator.h"
#include "RHI/GpuBuffer.h"
#include "RHI/ShaderCompiler.h"
#include "Vertex.h"

bool NormalsPass::CreatePipelines(const RenderInitContext& ctx)
{
    ShaderResult vs = ctx.shaders->Compile({ L"VertexShader.hlsl", ShaderTarget::VS });
    ShaderResult tvs = ctx.shaders->Compile({ L"TessVS.hlsl", ShaderTarget::VS });
    ShaderResult ths = ctx.shaders->Compile({ L"TessHS.hlsl", ShaderTarget::HS });
    ShaderResult tds = ctx.shaders->Compile({ L"TessDS.hlsl", ShaderTarget::DS });
    ShaderResult gs = ctx.shaders->Compile({ L"NormalsGS.hlsl", ShaderTarget::GS });
    ShaderResult ps = ctx.shaders->Compile({ L"NormalsPs.hlsl", ShaderTarget::PS });
    if (!vs.ok || !ps.ok || !tvs.ok || !ths.ok || !tds.ok || !gs.ok)
        return false;

    auto pso = PipelineBuilder(ctx.rootSignature)
        .VS(vs.bytecode).GS(gs.bytecode).PS(ps.bytecode).InputLayout(kVertexLayout)
        .RenderTarget(kHdrFormat).DepthFormat(kDepthFormat)
        .Cull(D3D12_CULL_MODE_NONE)
        .DepthTest(true, D3D12_COMPARISON_FUNC_LESS_EQUAL).DepthWrite(false)
        .TryBuild(ctx.device, L"Normals PSO");

    auto tessPso = PipelineBuilder(ctx.rootSignature)
        .VS(tvs.bytecode).HS(ths.bytecode).DS(tds.bytecode).GS(gs.bytecode).PS(ps.bytecode).InputLayout(kVertexLayout)
        .Topology(D3D12_PRIMITIVE_TOPOLOGY_TYPE_PATCH)
        .RenderTarget(kHdrFormat).DepthFormat(kDepthFormat)
        .Cull(D3D12_CULL_MODE_NONE)
        .DepthTest(true, D3D12_COMPARISON_FUNC_LESS_EQUAL).DepthWrite(false)
        .TryBuild(ctx.device, L"Normals Tess PSO");

    if (!pso || !tessPso)
    {
        ctx.shaders->ReportError(PsoErrorKey(), "CreateGraphicsPipelineState failed (see D3D12 debug output)");
        return false;
    }

    ReplacePso(ctx, m_pso, std::move(pso));
    ReplacePso(ctx, m_tessPso, std::move(tessPso));
    return true;
}

void NormalsPass::Execute(RenderContext& ctx)
{
    ID3D12GraphicsCommandList* cmd = ctx.cmd;
    const RenderScene& scene = *ctx.scene;

    hlsl::DebugConstants dc{};
    dc.lineLength = scene.normalLength;
    dc.lineWidth = scene.normalWidth;
    dc.tint = hlsl::float3(scene.normalBrightness);
    dc.viewportSize = hlsl::float2(scene.viewport.Width, scene.viewport.Height);
    cmd->SetGraphicsRoot32BitConstants(RP_Debug, kDebugConstantCount, &dc, 0);

    ID3D12PipelineState* current = nullptr;
    for (uint32_t idx : scene.cameraDraws)
    {
        const DrawItem& d = scene.draws[idx];
        const DrawConstantsGpu& cb = ctx.drawConstants[idx];

        const bool tess = IsTessellated(d);
        ID3D12PipelineState* pso = tess ? m_tessPso.Get() : m_pso.Get();
        if (pso != current)
        {
            cmd->SetPipelineState(pso);
            cmd->IASetPrimitiveTopology(tess ? D3D_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST
                : D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            current = pso;
        }

        cmd->SetGraphicsRootConstantBufferView(RP_Object, cb.object);
        cmd->SetGraphicsRootConstantBufferView(RP_Material, cb.material);
        cmd->SetGraphicsRootDescriptorTable(RP_MaterialTex, d.materialTable);

        D3D12_VERTEX_BUFFER_VIEW vbv = d.vertexBuffer->VertexView();
        D3D12_INDEX_BUFFER_VIEW  ibv = d.indexBuffer->IndexView();
        cmd->IASetVertexBuffers(0, 1, &vbv);
        cmd->IASetIndexBuffer(&ibv);
        cmd->DrawIndexedInstanced(d.indexBuffer->Count(), 1, 0, 0, 0);
    }
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}
