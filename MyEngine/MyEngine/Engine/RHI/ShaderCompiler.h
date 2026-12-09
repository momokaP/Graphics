#pragma once
#include <wrl.h>
#include <filesystem>
#include <string>
#include <vector>
#include <cstdint>
#include <d3dcommon.h> // D3D_SHADER_MODEL
#include <map>
#include <set>

#include "RHI/ShaderCache.h"

// 셰이더 모델은 이곳에서만 정한다. 두 줄은 항상 같은 버전이어야 함
#define ENGINE_SM_SUFFIX L"6_6"
inline constexpr D3D_SHADER_MODEL kRequiredShaderModel = D3D_SHADER_MODEL_6_6;

struct IDxcUtils;
struct IDxcCompiler3;
struct IDxcIncludeHandler;

// 셰이더 타깃은 이곳에서만 정한다
namespace ShaderTarget
{
	inline constexpr const wchar_t* VS = L"vs_" ENGINE_SM_SUFFIX;
	inline constexpr const wchar_t* PS = L"ps_" ENGINE_SM_SUFFIX;
	inline constexpr const wchar_t* CS = L"cs_" ENGINE_SM_SUFFIX;
	inline constexpr const wchar_t* HS = L"hs_" ENGINE_SM_SUFFIX;
	inline constexpr const wchar_t* DS = L"ds_" ENGINE_SM_SUFFIX;
	inline constexpr const wchar_t* GS = L"gs_" ENGINE_SM_SUFFIX;
}

struct ShaderDesc
{
	std::filesystem::path file;
	const wchar_t* target = nullptr;
	std::wstring entry = L"main";
	std::vector<std::wstring> defines;
};

struct ShaderResult
{
	bool ok = false;
	std::vector<uint8_t> bytecode;
	std::string messages;  // 에러 + 경고 (성공해도 경고가 있을 수 있음)
	std::vector<std::filesystem::path> dependencies; // 본 파일 + 실제로 읽은 include
};

// DXC 래퍼. DX12 전용 도구라 RHI 계층에 둔다.
class ShaderCompiler
{
public:
	ShaderCompiler();                                    
	~ShaderCompiler();
	ShaderCompiler(const ShaderCompiler&) = delete;
	ShaderCompiler& operator=(const ShaderCompiler&) = delete;

	void Init(const std::filesystem::path& sourceDir, const std::filesystem::path& cacheDir);
	ShaderCache& Cache() { return m_cache; }
	float compileMs = 0.0f;

	ShaderResult Compile(const ShaderDesc& desc); // 실패해도 예외 없음
	std::vector<uint8_t> CompileOrThrow(const ShaderDesc& desc); // Compile을 감싸 실패 시 예외
	
	const std::filesystem::path& SourceDir() const { return m_sourceDir; }
	
	// ── 에러 목록: 파일 이름 → 마지막 에러 메시지 (성공하면 그 파일의 항목이 지워짐) ──
	const std::map<std::string, std::string>& Errors() const { return m_errors; }
	void ReportError(const std::string& key, const std::string& message) { m_errors[key] = message; }
	std::string ErrorSummary() const; // 메시지 박스용으로 전부 이어 붙임

	// ── 의존성 범위: Begin~End 사이의 모든 Compile이 읽은 파일을 모음 (패스 하나 단위) ──
	void BegineDependencyScope() { m_scopeDeps.clear(); m_scopeActive = true; }
	std::set<std::filesystem::path> EndDependencyScope() { m_scopeActive = false; return std::move(m_scopeDeps); }
	void ClearError(const std::string& key) { m_errors.erase(key); }
	
private:
	Microsoft::WRL::ComPtr<IDxcUtils> m_utils;
	Microsoft::WRL::ComPtr<IDxcCompiler3> m_compiler;
	Microsoft::WRL::ComPtr<IDxcIncludeHandler> m_includeHandler;
	std::filesystem::path m_sourceDir;
	std::map<std::string, std::string> m_errors;
	std::set<std::filesystem::path> m_scopeDeps;
	bool m_scopeActive = false;

	uint64_t MakeRequestKey(const ShaderDesc& desc, const std::vector<LPCWSTR>& args) const;
	ShaderCache m_cache;
	uint64_t m_compilerVersionHash = 0;
};