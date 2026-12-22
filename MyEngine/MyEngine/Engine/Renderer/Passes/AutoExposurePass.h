#pragma once
#include <wrl.h>
#include "Renderer/RenderPass.h"
#include "RHI/GpuResource.h"
#include "RHI/DescriptorHeap.h"

class AutoExposurePass : public RenderPass
{
public:
	const wchar_t* Name() const override { return L"Exposure"; }
	void Init(const RenderInitContext& ctx) override;
	bool CreatePipelines(const RenderInitContext& ctx) override;
	void Execute(RenderContext& ctx) override;

	D3D12_GPU_DESCRIPTOR_HANDLE ExposureSrv() const { return m_exposureSrv.gpu; }

private:
	Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSig;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> m_histogramPso, m_averagePso;
	GpuResource m_histogram, m_exposure;
	DescriptorHandle m_uavTable;
	DescriptorHandle m_exposureSrv;

};