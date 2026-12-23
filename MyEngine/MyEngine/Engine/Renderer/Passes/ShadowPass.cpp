#include "stdafx.h"
#include "Renderer/Passes/ShadowPass.h"
#include "Renderer/RenderTypes.h"
#include "Renderer/RenderScene.h"
#include "RHI/PipelineBuilder.h"
#include "RHI/LinearUploadAllocator.h"
#include "RHI/GpuBuffer.h"
#include "RHI/ShaderCompiler.h"
#include "Vertex.h"
#include "Renderer/GpuMarker.h"

void ShadowPass::Init(const RenderInitContext& ctx)
{
	m_shadowMap.CreateDepth(ctx.device, *ctx.dsvHeap, ctx.srvHeap,
		CASCADE_SIZE, CASCADE_SIZE, kDepthFormat, L"ShadowCascades", NUM_CASCADES);
}

bool ShadowPass::CreatePipelines(const RenderInitContext& ctx)
{
	ShaderResult vs = ctx.shaders->Compile({ L"VertexShader.hlsl", ShaderTarget::VS });
	ShaderResult ps = ctx.shaders->Compile({ L"ShadowPS.hlsl", ShaderTarget::PS });
	ShaderResult tvs = ctx.shaders->Compile({ L"TessVS.hlsl", ShaderTarget::VS });
	ShaderResult ths = ctx.shaders->Compile({ L"TessHS.hlsl", ShaderTarget::HS });
	ShaderResult tds = ctx.shaders->Compile({ L"TessDS.hlsl", ShaderTarget::DS });
	if (!vs.ok || !ps.ok || !tvs.ok || !ths.ok || !tds.ok) return false;

	auto opaque = PipelineBuilder(ctx.rootSignature)
		.VS(vs.bytecode).InputLayout(kVertexLayout)
		.DepthFormat(kDepthFormat).Cull(D3D12_CULL_MODE_NONE).DepthClip(false)
		.TryBuild(ctx.device, L"Shadow PSO");
	auto masked = PipelineBuilder(ctx.rootSignature)
		.VS(vs.bytecode).PS(ps.bytecode).InputLayout(kVertexLayout)
		.DepthFormat(kDepthFormat).Cull(D3D12_CULL_MODE_NONE).DepthClip(false)
		.TryBuild(ctx.device, L"Shadow Masked PSO");
	auto tess = PipelineBuilder(ctx.rootSignature)
		.VS(tvs.bytecode).HS(ths.bytecode).DS(tds.bytecode).InputLayout(kVertexLayout)
		.Topology(D3D12_PRIMITIVE_TOPOLOGY_TYPE_PATCH)
		.DepthFormat(kDepthFormat).Cull(D3D12_CULL_MODE_NONE).DepthClip(false)
		.TryBuild(ctx.device, L"Shadow Tess PSO");

	if (!opaque || !masked || !tess)
	{
		ctx.shaders->ReportError(PsoErrorKey(), "CreateGraphicsPipelineState failed (see D3D12 debug output)");
		return false;
	}
	ReplacePso(ctx, m_pso, std::move(opaque));
	ReplacePso(ctx, m_maskedPso, std::move(masked));
	ReplacePso(ctx, m_tessPso, std::move(tess));
	return true;
}

void ShadowPass::Execute(RenderContext& ctx)
{
	ID3D12GraphicsCommandList* cmd = ctx.cmd;
	const RenderScene& scene = *ctx.scene;

	m_shadowMap.Transition(cmd, D3D12_RESOURCE_STATE_DEPTH_WRITE);
	
	CD3DX12_VIEWPORT vp(0.0f, 0.0f, float(CASCADE_SIZE), float(CASCADE_SIZE));
	CD3DX12_RECT rect(0, 0, CASCADE_SIZE, CASCADE_SIZE);
	cmd->RSSetViewports(1, &vp);
	cmd->RSSetScissorRects(1, &rect);

	for (UINT c = 0; c < NUM_CASCADES; ++c)
	{
		const D3D12_CPU_DESCRIPTOR_HANDLE dsv = m_shadowMap.DsvSlice(c);
		cmd->OMSetRenderTargets(0, nullptr, FALSE, &dsv);
		cmd->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
		if (!scene.frame.shadowEnabled || c >= scene.frame.cascadeCount) continue;

		wchar_t name[16];
		swprintf_s(name, L"Cascade%u", c);
		GpuScope scope(cmd, ctx.profiler, name);

		hlsl::FrameConstants f = scene.frame;
		f.viewProj = f.cascadeViewProj[c];
		cmd->SetGraphicsRootConstantBufferView(RP_Frame, ctx.upload->Push(f));

		DrawList(cmd, ctx, scene.cascadeDraws[c]);
	}
	m_shadowMap.Transition(cmd, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
}

void ShadowPass::DrawList(ID3D12GraphicsCommandList* cmd, RenderContext& ctx, const std::vector<uint32_t>& list)
{
	const RenderScene scene = *ctx.scene;

	ID3D12PipelineState* current = nullptr;
	for (uint32_t idx : list)
	{
		const DrawItem& d = scene.draws[idx];
		const DrawConstantsGpu& cb = ctx.drawConstants[idx];

		const bool tess = IsTessellated(d);
		ID3D12PipelineState* pso = tess ? m_tessPso.Get()
			: (d.material.textureFlags & MAT_ALPHA_MASK) ? m_maskedPso.Get() : m_pso.Get();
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
		D3D12_INDEX_BUFFER_VIEW ibv = d.indexBuffer->IndexView();
		cmd->IASetVertexBuffers(0, 1, &vbv);
		cmd->IASetIndexBuffer(&ibv);
		cmd->DrawIndexedInstanced(d.indexBuffer->Count(), 1, 0, 0, 0);
	}
	cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

