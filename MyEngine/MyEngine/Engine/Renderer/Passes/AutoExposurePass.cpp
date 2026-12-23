#include "stdafx.h"
#include "Renderer/Passes/AutoExposurePass.h"
#include "Renderer/RenderScene.h"
#include "Renderer/GpuMarker.h"
#include "RHI/RootSignatureBuilder.h"
#include "RHI/PipelineBuilder.h"
#include "RHI/ShaderCompiler.h"
#include "RHI/Texture.h"
#include "DXSampleHelper.h"

void AutoExposurePass::Init(const RenderInitContext& ctx)
{
	constexpr auto ALL = D3D12_SHADER_VISIBILITY_ALL;
	RootSignatureBuilder rs;
	rs.Constants(sizeof(hlsl::ExposureConstants) / 4, 0, ALL)
		.Table(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, ALL)	// t0 sceneColor
		.Table(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 2, 0, ALL);	// u0 히스토그램, u1 노출
	m_rootSig = rs.Build(ctx.device, L"Exposure RootSig");

	auto makeBuffer = [&](GpuResource& r, UINT64 bytes, const wchar_t* name)
		{
			auto heap = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);
			auto desc = CD3DX12_RESOURCE_DESC::Buffer(bytes, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
			Microsoft::WRL::ComPtr<ID3D12Resource> res;
			ThrowIfFailed(ctx.device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
				D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&res)));
			r.Attach(res, D3D12_RESOURCE_STATE_COMMON);
			r.SetName(name);
		};
	makeBuffer(m_histogram, HISTOGRAM_BINS * 4, L"Luminance Histogram");
	makeBuffer(m_exposure, EXPOSURE_BUFFER_COUNT * 4, L"Exposure");

	m_uavTable = ctx.srvHeap->Allocate(2);
	D3D12_UNORDERED_ACCESS_VIEW_DESC raw = {}; // ByteAddressBuffer
	raw.Format = DXGI_FORMAT_R32_TYPELESS;
	raw.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
	raw.Buffer.NumElements = HISTOGRAM_BINS;
	raw.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;
	ctx.device->CreateUnorderedAccessView(m_histogram.Get(), nullptr, &raw, ctx.srvHeap->Cpu(m_uavTable.index));

	D3D12_UNORDERED_ACCESS_VIEW_DESC st = {}; // StructuredBuffer<float>
	st.Format = DXGI_FORMAT_UNKNOWN;
	st.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
	st.Buffer.NumElements = EXPOSURE_BUFFER_COUNT;
	st.Buffer.StructureByteStride = 4;
	ctx.device->CreateUnorderedAccessView(m_exposure.Get(), nullptr, &st, ctx.srvHeap->Cpu(m_uavTable.index + 1));

	m_exposureSrv = ctx.srvHeap->Allocate();
	D3D12_SHADER_RESOURCE_VIEW_DESC srv = {};
	srv.Format = DXGI_FORMAT_UNKNOWN;
	srv.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
	srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srv.Buffer.NumElements = EXPOSURE_BUFFER_COUNT;
	srv.Buffer.StructureByteStride = 4;
	ctx.device->CreateShaderResourceView(m_exposure.Get(), &srv, m_exposureSrv.cpu);
}

bool AutoExposurePass::CreatePipelines(const RenderInitContext& ctx)
{
	ShaderResult hist = ctx.shaders->Compile({ L"LumHistogramCS.hlsl", ShaderTarget::CS });
	ShaderResult avg = ctx.shaders->Compile({ L"LumAverageCS.hlsl", ShaderTarget::CS });
	if (!hist.ok || !avg.ok) return false;

	auto h = TryBuildCompute(ctx.device, m_rootSig.Get(), hist.bytecode, L"Histogram PSO");
	auto a = TryBuildCompute(ctx.device, m_rootSig.Get(), avg.bytecode, L"Average PSO");
	if (!h || !a)
	{
		ctx.shaders->ReportError(PsoErrorKey(), "CreateComputePipelineState failed (see D3D12 debug output)");
		return false;
	}
	ReplacePso(ctx, m_histogramPso, std::move(h));
	ReplacePso(ctx, m_averagePso, std::move(a));
	return true;
}

void AutoExposurePass::Execute(RenderContext& ctx)
{
	ID3D12GraphicsCommandList* cmd = ctx.cmd;
	const RenderScene& scene = *ctx.scene;
	const PostSettings& s = scene.post;

	hlsl::ExposureConstants c{};
	c.originX = UINT(scene.viewport.TopLeftX);
	c.originY = UINT(scene.viewport.TopLeftY);
	c.width = UINT(scene.viewport.Width);
	c.height = UINT(scene.viewport.Height);
	c.minLogLum = s.minLogLum;
	c.logLumRange = s.maxLogLum - s.minLogLum;
	c.lowPercent = s.lowPercent;
	c.highPercent = s.highPercent;
	c.deltaTime = s.deltaTime;
	c.exposureCompensation = s.exposureCompensation;
	c.adaptSpeedUp = s.adaptSpeedUp;
	c.adaptSpeedDown = s.adaptSpeedDown;

	cmd->SetComputeRootSignature(m_rootSig.Get());
	cmd->SetComputeRoot32BitConstants(0, sizeof(c) / 4, &c, 0);
	cmd->SetComputeRootDescriptorTable(1, ctx.targets->sceneColor->srv.gpu);
	cmd->SetComputeRootDescriptorTable(2, m_uavTable.gpu);

	// 버퍼는 지난 프레임 실행이 끝나며 COMMON으로 돌아가 있음 → 추적 상태를 실제에 맞춘 뒤 명시적으로 전환
	m_histogram.SetTrackedState(D3D12_RESOURCE_STATE_COMMON);
	m_exposure.SetTrackedState(D3D12_RESOURCE_STATE_COMMON);
	m_histogram.Transition(cmd, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
	m_exposure.Transition(cmd, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);

	auto histBarrier = CD3DX12_RESOURCE_BARRIER::UAV(m_histogram.Get());
	{
		GpuScope scope(cmd, ctx.profiler, L"Histogram");
		cmd->SetPipelineState(m_histogramPso.Get());
		cmd->Dispatch((c.width + 15) / 16, (c.height + 15) / 16, 1);
	}
	cmd->ResourceBarrier(1, &histBarrier);          // Histogram의 쓰기가 끝난 뒤 Average가 읽음
	{
		GpuScope scope(cmd, ctx.profiler, L"Average");
		cmd->SetPipelineState(m_averagePso.Get());
		cmd->Dispatch(1, 1, 1);
	}
	m_exposure.Transition(cmd, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);   // 톤매핑 PS가 읽음
}
