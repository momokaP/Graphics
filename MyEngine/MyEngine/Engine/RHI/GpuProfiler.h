#pragma once
#include <d3d12.h>
#include <wrl.h>
#include <string>
#include <unordered_map>
#include <vector>

// GPU 타임스탬프로 구간별 시간 측정
//   기록: BeginScope/EndScope (EndQuery 2개) → EndFrame에서 ResolveQueryData → 리드백 슬롯
//   읽기: kFrameCount 프레임 뒤, 그 슬롯의 fence를 통과한 시점에 ReadResults
class GpuProfiler
{
public:
	static constexpr UINT kMaxScopes = 128;

	struct Result
	{
		std::wstring name;
		int depth = 0;
		float ms = 0.0f;
		float avgMs = 0.0f;
	};

	void Init(ID3D12Device* device, ID3D12CommandQueue* queue, UINT frameCount);

	void BeginFrame(UINT frameIndex);
	UINT BeginScope(ID3D12GraphicsCommandList* cmd, const wchar_t* name);
	void EndScope(ID3D12GraphicsCommandList* cmd, UINT scope);
	void EndFrame(ID3D12GraphicsCommandList* cmd);
	void ReadResults(UINT frameIndex);

	const std::vector<Result>& Results() const { return m_results; }

private:
	struct Scope { std::wstring name; int depth; UINT beginQuery; };
	struct Slot { std::vector<Scope> scopes; UINT queryCount = 0; bool pending = false; };

	UINT QueryBase(UINT frameIndex) const { return frameIndex * kMaxScopes * 2; }

	Microsoft::WRL::ComPtr<ID3D12QueryHeap> m_heap;
	Microsoft::WRL::ComPtr<ID3D12Resource> m_readback;
	std::vector<Slot> m_slots;
	UINT m_frameIndex = 0;
	int m_depth = 0;
	UINT64 m_frequency = 0;

	std::vector<Result> m_results;
	std::unordered_map<std::wstring, float> m_avg;
};