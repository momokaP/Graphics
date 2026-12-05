#include "stdafx.h"
#include "RHI/GpuProfiler.h"
#include "DXSampleHelper.h"

void GpuProfiler::Init(ID3D12Device* device, ID3D12CommandQueue* queue, UINT frameCount)
{
	ThrowIfFailed(queue->GetTimestampFrequency(&m_frequency));

	D3D12_QUERY_HEAP_DESC hd = {};
	hd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
	hd.Count = frameCount * kMaxScopes * 2; // 슬롯 × 구간 × (시작, 끝)
	ThrowIfFailed(device->CreateQueryHeap(&hd, IID_PPV_ARGS(&m_heap)));
	m_heap->SetName(L"GPU Profiler Queries");

	auto heap = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_READBACK);
	auto desc = CD3DX12_RESOURCE_DESC::Buffer(UINT64(hd.Count) * sizeof(UINT64));
	ThrowIfFailed(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
		D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&m_readback)));
	m_readback->SetName(L"GPU Profiler Readback");

	m_slots.resize(frameCount);
}

void GpuProfiler::BeginFrame(UINT frameIndex)
{
	m_frameIndex = frameIndex;
	Slot& s = m_slots[frameIndex];
	s.scopes.clear(); // 이 슬롯의 지난 결과는 ReadResults에서 이미 읽었음
	s.queryCount = 0;
	m_depth = 0;
}

UINT GpuProfiler::BeginScope(ID3D12GraphicsCommandList* cmd, const wchar_t* name)
{
	Slot& s = m_slots[m_frameIndex];
	if (s.queryCount + 2 > kMaxScopes * 2)
	{
		static bool warned = false;
		if (!warned) 
		{ 
			OutputDebugStringA("[GpuProfiler] kMaxScopes exceeded, later scopes dropped\n");
			warned = true;
		}
		return UINT_MAX;
	}
	const UINT q = s.queryCount;
	s.queryCount += 2;
	cmd->EndQuery(m_heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, QueryBase(m_frameIndex) + q);
	s.scopes.push_back({ name, m_depth++,q });
	return UINT(s.scopes.size() - 1);
}

void GpuProfiler::EndScope(ID3D12GraphicsCommandList* cmd, UINT scope)
{
	if (scope == UINT_MAX) return;
	--m_depth;
	const Scope& sc = m_slots[m_frameIndex].scopes[scope];
	cmd->EndQuery(m_heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, QueryBase(m_frameIndex) + sc.beginQuery + 1);
}

void GpuProfiler::EndFrame(ID3D12GraphicsCommandList* cmd)
{
	Slot& s = m_slots[m_frameIndex];
	if (s.queryCount == 0) return;
	const UINT base = QueryBase(m_frameIndex);
	cmd->ResolveQueryData(m_heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, base, s.queryCount,
		m_readback.Get(), UINT64(base) * sizeof(UINT64));
	s.pending = true;
}

void GpuProfiler::ReadResults(UINT frameIndex)
{
	Slot& s = m_slots[frameIndex];
	if (!s.pending) return;
	s.pending = false;

	const SIZE_T begin = SIZE_T(QueryBase(frameIndex) * sizeof(UINT64));
	const D3D12_RANGE readRange = { begin, begin + SIZE_T(s.queryCount) * sizeof(UINT64) };
	void* mapped = nullptr;
	ThrowIfFailed(m_readback->Map(0, &readRange, &mapped));
	const UINT64* ticks = reinterpret_cast<const UINT64*>(static_cast<const uint8_t*>(mapped) + begin);

	m_results.clear();
	for (const Scope& sc : s.scopes)
	{
		const UINT64 t0 = ticks[sc.beginQuery], t1 = ticks[sc.beginQuery + 1];
		const float ms = (t1 > t0) ? float(double(t1 - t0) * 1000.0 / double(m_frequency)) : 0.0f;

		auto [it, inserted] = m_avg.try_emplace(sc.name, ms);
		if (!inserted) it->second = it->second * 0.95f + ms * 0.05f; // 지수 이동 평균
		m_results.push_back({ sc.name, sc.depth, ms, it->second });
	}
	
	const D3D12_RANGE noWrite = { 0,0 };
	m_readback->Unmap(0, &noWrite);
}
