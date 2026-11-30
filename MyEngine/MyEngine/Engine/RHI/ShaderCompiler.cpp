#include "stdafx.h"
#include "RHI/ShaderCompiler.h"

#include <dxcapi.h>
#include <stdexcept>
#include "DXSampleHelper.h"
#include <set>

#pragma comment(lib, "dxcompiler.lib")

using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;

namespace
{
	// 기본 include 핸들러를 감싸서 "실제로 읽은 파일"을 기록 (핫 리로드 의존성용)
	//   Compile 호출 동안만 스택에 존재 → 참조 카운트는 형식만 맞춤
	class RecordingIncludeHandler final : public IDxcIncludeHandler
	{
	public:
		RecordingIncludeHandler(IDxcIncludeHandler* inner, const fs::path& baseDir, std::set<fs::path>& out)
			: m_inner(inner), m_baseDir(baseDir), m_out(out) {}
	
		HRESULT STDMETHODCALLTYPE LoadSource(LPCWSTR fileName, IDxcBlob** includeSource) override
		{
			const HRESULT hr = m_inner->LoadSource(fileName, includeSource);
			if (SUCCEEDED(hr)) // DXC는 include 경로 후보를 여러 개 시도함 → 성공한 것만 기록
				m_out.insert(Normalize(fileName));
			return hr;
		}

		HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override
		{
			if (riid == __uuidof(IDxcIncludeHandler) || riid == __uuidof(IUnknown))
			{
				*ppv = static_cast<IDxcIncludeHandler*>(this);
				AddRef();
				return S_OK;
			}
			*ppv = nullptr;
			return E_NOINTERFACE;
		}
		ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refs; }
		ULONG STDMETHODCALLTYPE Release() override { return --m_refs; }

	private:
		fs::path Normalize(const fs::path& p) const
		{
			const fs::path abs = p.is_relative() ? m_baseDir / p : p;
			std::error_code ec;
			const fs::path c = fs::weakly_canonical(abs, ec); // "./", "..", 대소문자 경로 정리
			return ec ? abs.lexically_normal() : c;
		}

		IDxcIncludeHandler* m_inner;
		fs::path m_baseDir;
		std::set<fs::path>& m_out;
		ULONG m_refs = 1;
	};

}

ShaderCompiler::ShaderCompiler() = default;
ShaderCompiler::~ShaderCompiler() = default;

void ShaderCompiler::Init(const fs::path& sourceDir, const std::filesystem::path& cacheDir)
{
	m_sourceDir = sourceDir;
	ThrowIfFailed(DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&m_utils)));
	ThrowIfFailed(DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&m_compiler)));
	ThrowIfFailed(m_utils->CreateDefaultIncludeHandler(&m_includeHandler)); // #include "X.hlsli" 처리

	m_cache.Init(cacheDir, sourceDir);
	UINT32 ver[3] = {};
	ComPtr<IDxcVersionInfo> vi;
	if (SUCCEEDED(m_compiler.As(&vi))) vi->GetVersion(&ver[0], &ver[1]);
	ComPtr<IDxcVersionInfo2> vi2;
	if (SUCCEEDED(m_compiler.As(&vi2)))
	{
		char* commit = nullptr;
		if (SUCCEEDED(vi2->GetCommitInfo(&ver[2], &commit)) && commit) CoTaskMemFree(commit);
	}
	m_compilerVersionHash = HashBytes(ver, sizeof(ver));
}

ShaderResult ShaderCompiler::Compile(const ShaderDesc& desc)
{
	ShaderResult r;
	const fs::path fullPath = m_sourceDir / desc.file;
	const std::string key = desc.file.string();

	std::set<fs::path> deps;
	{
		std::error_code ec;
		const fs::path c = fs::weakly_canonical(fullPath, ec);
		deps.insert(ec ? fullPath : c); // 본 파일은 읽기 전에 기록 → 파일이 없어서 실패해도 "생기면" 다시 시도
	}
	auto finish = [&](ShaderResult& res) -> ShaderResult&
		{
			res.dependencies.assign(deps.begin(), deps.end());
			if (m_scopeActive) m_scopeDeps.insert(deps.begin(), deps.end());
			return res;
		};

	// ── 인자 (dxc.exe 명령줄과 같은 형식) ──
	const std::wstring includeDir = m_sourceDir.wstring();
	std::vector<LPCWSTR> args = {
		fullPath.c_str(),            // 에러 메시지에 표시할 파일 이름 (첫 인자)
		L"-E", desc.entry.c_str(),
		L"-T", desc.target,
		L"-I", includeDir.c_str(),
		L"-HV", L"2021",             // HLSL 버전 명시 (최신 DXC의 기본값이지만 명시해 둠)
		L"-Zpr", // 행렬을 행 우선으로 패킹 (C++ SimpleMath와 같은 메모리 배치)
		L"-D", L"ENGINE_SHADER_COMPILER", // 이 컴파일러를 거쳤다는 표시(ShaderInterop.h가 검사)
#ifdef _DEBUG
		L"-Od",                      // 최적화 끔: 디버깅 시 변수가 사라지지 않게
		L"-Zi", L"-Qembed_debug",    // 디버그 정보를 DXIL 안에 포함 (4-2에서 PIX 소스 디버깅에 사용)
#else
		L"-O3",
#endif
	};
	for (const std::wstring& d : desc.defines) { args.push_back(L"-D"); args.push_back(d.c_str()); }

	// ── 캐시 조회 ──
	const uint64_t requestKey = MakeRequestKey(desc, args);
	{
		std::set<fs::path> cachedDeps;
		if (m_cache.TryLoad(requestKey, r.bytecode, cachedDeps))
		{
			deps.insert(cachedDeps.begin(), cachedDeps.end());
			r.ok = true;
			m_errors.erase(key);
			return finish(r);
		}
	}

	// ── 소스 읽기 ──
	ComPtr<IDxcBlobEncoding> source;
	if (FAILED(m_utils->LoadFile(fullPath.c_str(), nullptr, &source)))
	{
		r.messages = "Shader file not found: " + fullPath.string();
		m_errors[key] = r.messages;
		return finish(r);
	}

	DxcBuffer buffer = {};
	buffer.Ptr = source->GetBufferPointer();
	buffer.Size = source->GetBufferSize();
	buffer.Encoding = DXC_CP_UTF8;

	// ── 컴파일 ──
	const auto t0 = std::chrono::high_resolution_clock::now();
	ComPtr<IDxcResult> result;
	RecordingIncludeHandler include(m_includeHandler.Get(), m_sourceDir, deps);
	ThrowIfFailed(m_compiler->Compile(&buffer, args.data(), UINT32(args.size()),
		&include, IID_PPV_ARGS(&result))); // 이 HRESULT는 "호출 자체"의 성공 여부
	compileMs += std::chrono::duration<float, std::milli>(std::chrono::high_resolution_clock::now() - t0).count();

	// ── 에러/경고 메시지 (성공해도 경고가 있을 수 있음) ──
	ComPtr<IDxcBlobUtf8> errors;
	result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr);
	if (errors && errors->GetStringLength() > 0)
	{
		r.messages = errors->GetStringPointer();
		OutputDebugStringA(r.messages.c_str());
	}

	HRESULT status = S_OK;
	result->GetStatus(&status);
	if (FAILED(status))
	{
		if(r.messages.empty()) r.messages = "Unknown compile error";
		m_errors[key] = r.messages; // 실패 기록
		return finish(r); // ok = false, bytecode 비어 있음
	}

	// ── DXIL 꺼내기 ──
	ComPtr<IDxcBlob> object;
	ThrowIfFailed(result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&object), nullptr));
	const auto* p = static_cast<const uint8_t*>(object->GetBufferPointer());
	r.bytecode.assign(p, p + object->GetBufferSize());
	r.ok = true;
	m_errors.erase(key); // 이 파일은 이제 정상
	m_cache.Store(requestKey, deps, r.bytecode);
	return finish(r);
}

std::vector<uint8_t> ShaderCompiler::CompileOrThrow(const ShaderDesc& desc)
{
	ShaderResult r = Compile(desc);
	if (!r.ok)
		throw std::runtime_error(desc.file.string() + "\n\n" + r.messages); // DXC 에러 내용까지
	return std::move(r.bytecode);
}

std::string ShaderCompiler::ErrorSummary() const
{
	std::string s;
	for (const auto& [file, msg] : m_errors)
		s += "[" + file + "]\n" + msg + "\n";
	return s;
}

uint64_t ShaderCompiler::MakeRequestKey(const ShaderDesc& desc, const std::vector<LPCWSTR>& args) const
{
	uint64_t h = HashBytes(&m_compilerVersionHash, sizeof(m_compilerVersionHash));
	const std::wstring rel = desc.file.generic_wstring();
	h = HashBytes(rel.data(), rel.size() * sizeof(wchar_t), h);

	for (size_t i = 0; i < args.size(); ++i)
	{
		if (wcscmp(args[i], L"-I") == 0) { ++i; continue; }
		h = HashBytes(args[i], wcslen(args[i]) * sizeof(wchar_t), h);
		h = HashBytes("\0", 1, h);
	}
	return h;
}
