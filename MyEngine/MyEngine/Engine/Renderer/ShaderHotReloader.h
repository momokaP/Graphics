#pragma once
#include <chrono>
#include <filesystem>
#include <map>
#include <set>
#include <vector>

class RenderPass;

	// 셰이더 파일 감시 + "어떤 파일이 바뀌면 어떤 패스를 다시 만들지"
	// 개발 도구: 폴링(수정 시각 비교) + 디바운스
class ShaderHotReloader
{
public:
	// 패스의 CreatePipelines가 읽은 파일 목록 등록
	//   성공: 목록 교체 (include를 지웠으면 더 이상 감시하지 않음)
	//   실패: 기존 목록에 합침 (에러 때문에 일부 include를 못 읽었을 수 있으니 줄이지 않음)
	void SetDependencies(RenderPass* pass, std::set<std::filesystem::path> deps, bool success);

	// 매 프레임 호출. 바뀐 파일이 있고 충분히 조용해졌으면 다시 만들 패스 목록 반환
	std::vector<RenderPass*> Poll();

	bool enabled = true;

private:
	using Clock = std::chrono::steady_clock;

	std::map<RenderPass*, std::set<std::filesystem::path>> m_passDeps;
	std::map<std::filesystem::path, std::filesystem::file_time_type> m_stamps; // 파일 → 마지막으로 본 수정 시각

	std::set<std::filesystem::path> m_pending; // 바뀌었지만 아직 처리 안 한 파일
	Clock::time_point m_lastChange{};
	Clock::time_point m_nextPoll{};
};