#include "stdafx.h"
#include "RHI/ShaderCache.h"
#include <fstream>

namespace fs = std::filesystem;

namespace
{
	constexpr uint32_t kMagic = 0x4353454D;   // "MESC" (MyEngine Shader Cache)
	constexpr uint32_t kVersion = 1;            // 형식을 바꾸면 올림 → 옛 파일은 자동 무효

	template<typename T> void Write(std::ofstream& f, const T& v) { f.write(reinterpret_cast<const char*>(&v), sizeof(T)); }
	template<typename T> bool Read(std::ifstream& f, T& v) { return bool(f.read(reinterpret_cast<char*>(&v), sizeof(T))); }
}

uint64_t HashBytes(const void* data, size_t size, uint64_t h)
{
	const auto* p = static_cast<const uint8_t*>(data);
	for (size_t i = 0; i < size; ++i) { h ^= p[i]; h *= 1099511628211ull; }
	return h;
}

bool HashFile(const fs::path& path, uint64_t& out)
{
	std::ifstream f(path, std::ios::binary);
	if (!f) return false;
	std::vector<char> buf((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	out = HashBytes(buf.data(), buf.size());
	return true;
}

void ShaderCache::Init(const fs::path& cacheDir, const fs::path& sourceDir)
{
	m_dir = cacheDir;
	m_sourceDir = sourceDir;
	std::error_code ec;
	fs::create_directories(m_dir, ec);
}

fs::path ShaderCache::EntryPath(uint64_t key) const
{
	wchar_t name[32];
	swprintf_s(name, L"%016llx.bin", key);
	return m_dir / name;
}

bool ShaderCache::TryLoad(uint64_t key, std::vector<uint8_t>& outBytecode, std::set<fs::path>& outDeps)
{
	std::ifstream f(EntryPath(key), std::ios::binary);
	uint32_t magic = 0, version = 0, depCount = 0;
	if (!f || !Read(f, magic) || !Read(f, version) || magic != kMagic || version != kVersion || !Read(f, depCount))
	{
		++misses; return false;
	}

	// ── 의존 파일 검증: 저장된 내용 해시와 지금 내용이 같아야 함 ──
	std::set<fs::path> deps;
	for (uint32_t i = 0; i < depCount; ++i)
	{
		uint32_t len = 0; uint64_t savedHash = 0;
		if (!Read(f, len)) { ++misses; return false; }
		std::string rel(len, '\0');
		f.read(rel.data(), len);
		if (!Read(f, savedHash)) { ++misses; return false; }

		const fs::path abs = m_sourceDir / fs::path(std::u8string(rel.begin(), rel.end()));
		uint64_t nowHash = 0;
		if (!HashFile(abs, nowHash) || nowHash != savedHash) { ++misses; return false; }   // 바뀜 → 무효
		deps.insert(abs);
	}

	uint64_t size = 0;
	if (!Read(f, size)) { ++misses; return false; }
	outBytecode.resize(size_t(size));
	if (!f.read(reinterpret_cast<char*>(outBytecode.data()), std::streamsize(size))) { ++misses; return false; }

	outDeps = std::move(deps);   // 적중해도 핫 리로드가 감시할 파일 목록은 필요
	++hits;
	return true;
}

void ShaderCache::Store(uint64_t key, const std::set<fs::path>& deps, const std::vector<uint8_t>& bytecode)
{
	const fs::path final = EntryPath(key);
	const fs::path temp = final.wstring() + L".tmp";
	{
		std::ofstream f(temp, std::ios::binary | std::ios::trunc);
		if (!f) return;   // 캐시는 실패해도 그만 (다음에 다시 컴파일)
		Write(f, kMagic); Write(f, kVersion);
		Write(f, uint32_t(deps.size()));
		for (const fs::path& d : deps)
		{
			const std::u8string u = d.lexically_relative(m_sourceDir).generic_u8string();   // 상대 경로로 저장
			const std::string rel(u.begin(), u.end());
			uint64_t h = 0;
			HashFile(d, h);
			Write(f, uint32_t(rel.size()));
			f.write(rel.data(), std::streamsize(rel.size()));
			Write(f, h);
		}
		Write(f, uint64_t(bytecode.size()));
		f.write(reinterpret_cast<const char*>(bytecode.data()), std::streamsize(bytecode.size()));
	}
	std::error_code ec;
	fs::rename(temp, final, ec);   // 다 쓴 뒤 이름 변경 → 쓰다가 죽어도 반쪽 파일이 남지 않음
}

void ShaderCache::Clear()
{
	std::error_code ec;
	for (const auto& e : fs::directory_iterator(m_dir, ec))
		fs::remove(e.path(), ec);
	hits = misses = 0;
}