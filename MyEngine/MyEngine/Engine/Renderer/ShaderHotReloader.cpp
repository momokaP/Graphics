#include "stdafx.h"
#include "Renderer/ShaderHotReloader.h"
#include "Renderer/RenderPass.h"

namespace fs = std::filesystem;
using namespace std::chrono_literals;

namespace
{
	constexpr auto kPollInterval = 100ms; // 수정 시각 확인 주기
	constexpr auto kQuietTime = 150ms; // 마지막 변경 후 이만큼 조용해야 컴파일 (저장 중 파일 방지)

	fs::file_time_type StampOf(const fs::path& p)
	{
		std::error_code ec;
		const auto t = fs::last_write_time(p, ec);
		return ec ? fs::file_time_type{} : t; // 없거나 잠긴 파일 → 기본값 (나중에 생기면 "변경"으로 잡힘)
;	}
}

void ShaderHotReloader::SetDependencies(RenderPass* pass, std::set<fs::path> deps, bool success)
{
	auto& current = m_passDeps[pass];
	if (success) current = std::move(deps);
	else current.insert(deps.begin(), deps.end());

	for (const fs::path& f : current)
		if (!m_stamps.count(f))
			m_stamps[f] = StampOf(f); // 새로 감시하는 파일은 지금 시각으로 (바로 "변경"으로 오인하지 않게)
}

std::vector<RenderPass*> ShaderHotReloader::Poll()
{
	if (!enabled) return {};

	const auto now = Clock::now();
	if (now < m_nextPoll) return {};
	m_nextPoll = now + kPollInterval;

	// ── 1) 수정 시각 비교 ──
	for (auto& [path, stamp] : m_stamps)
	{
		std::error_code ec;
		const auto t = fs::last_write_time(path, ec);
		if (ec) continue; // 저장 도중 잠깐 없거나 잠김 → 다음 폴링에서 다시
		if (t != stamp)
		{
			stamp = t;
			m_pending.insert(path);
			m_lastChange = now; // 변경이 계속되면 계속 미뤄짐 (디바운스)
		}
	}

	// ── 2) 디바운스: 마지막 변경 후 kQuietTime 동안 조용해야 진행 ──
	if (m_pending.empty() || now - m_lastChange < kQuietTime)
		return {};

	// ── 3) 바뀐 파일을 하나라도 쓰는 패스 ──
	std::vector<RenderPass*> passes;
	for(const auto&[pass,deps]:m_passDeps)
		for(const fs::path& f : m_pending)
			if (deps.count(f)) { passes.push_back(pass); break; }

	for (const fs::path& f : m_pending)
		OutputDebugStringW((L"[HotReload] changed: " + f.filename().wstring() + L"\n").c_str());

	m_pending.clear();
	return passes;
}
