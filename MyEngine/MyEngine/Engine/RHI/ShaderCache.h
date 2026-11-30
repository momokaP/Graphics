#pragma once
#include <cstdint>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

// FNV-1a 64비트: 빠르고 간단한 비암호화 해시 (개발용 캐시에 충분)
uint64_t HashBytes(const void* data, size_t size, uint64_t seed = 14695981039346656037ull);
bool HashFile(const std::filesystem::path& path, uint64_t& out);

// 셰이더 컴파일 결과 디스크 캐시
//   항목 = 의존 파일 목록(상대 경로 + 내용 해시) + DXIL
//   조회 시 의존 파일을 다시 해시해서 하나라도 다르면 무효
class ShaderCache
{
public:
	void Init(const std::filesystem::path& cacheDir, const std::filesystem::path& sourceDir);

	bool TryLoad(uint64_t requestKey, std::vector<uint8_t>& outBytecode,
		std::set<std::filesystem::path>& outDeps);

	void Store(uint64_t requestKey, const std::set<std::filesystem::path>& deps,
		const std::vector<uint8_t>& bytecode);

	void Clear();

	int hits = 0, misses = 0;
	
private:
	std::filesystem::path EntryPath(uint64_t key) const;
	std::filesystem::path m_dir, m_sourceDir;
};