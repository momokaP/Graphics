#include "stdafx.h"
#include "Renderer/Passes/BrdfLutPass.h"
#include "RHI/RootSignatureBuilder.h"
#include "RHI/PipelineBuilder.h"
#include "RHI/ShaderCompiler.h"

void BrdfLutPass::Init(const RenderInitContext& ctx)
{
	RootSignatureBuilder rs;
	rs.Table(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0, D3D12_SHADER_VISIBILITY_ALL); // u0 (CS는 ALL)
	m_rootSig = rs.Build(ctx.device, L"BrdfLut RootSig");

	m_lut.CreateUavTexture(ctx.device, *ctx.srvHeap, kSize, kSize, kFormat, L"BRDF LUT");
}

bool BrdfLutPass::CreatePipelines(const RenderInitContext& ctx)
{
	ShaderResult cs = ctx.shaders->Compile({ L"BrdfLutCS.hlsl", ShaderTarget::CS });
	if (!cs.ok) return false;

	auto pso = TryBuildCompute(ctx.device, m_rootSig.Get(), cs.bytecode, L"BrdfLut PSO");
	if (!pso)
	{
		ctx.shaders->ReportError(PsoErrorKey(), "CreateComputePipelineState failed (see D3D12 debug output)");
		return false;
	}
	ReplacePso(ctx, m_pso, std::move(pso));
	m_dirty = true;
	return true;
}

void BrdfLutPass::Execute(RenderContext& ctx)
{
	ID3D12GraphicsCommandList* cmd = ctx.cmd;

	m_lut.Transition(cmd, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
	cmd->SetComputeRootSignature(m_rootSig.Get()); // 그래픽 루트 시그니처와 별개 슬롯 → 서로 안 지움
	cmd->SetPipelineState(m_pso.Get());
	cmd->SetComputeRootDescriptorTable(0, m_lut.uav.gpu);
	cmd->Dispatch((kSize + 7) / 8, (kSize + 7) / 8, 1); // 스레드 그룹 8×8 → 64×64 그룹
	m_lut.Transition(cmd, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

	m_dirty = false;
}
