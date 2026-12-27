#include "Shader.h"

#include <d3d12shader.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string_view>

namespace
{
	namespace fs = std::filesystem;

	void AddCacheBytes(std::uint64_t& Hash, std::string_view Bytes)
	{
		for (const unsigned char Byte : Bytes)
		{
			Hash = (Hash ^ Byte) * 1099511628211ull;
		}
		Hash = (Hash ^ 0xffu) * 1099511628211ull;
	}

	fs::path GetShaderCachePath(const fs::path& SourcePath, std::string_view Entry,
		std::string_view Profile, UINT Flags, const D3D_SHADER_MACRO* Macros)
	{
		std::error_code Error;
		const fs::path Root = fs::weakly_canonical(FEnginePathHelper::GetEngineShadersPath(), Error);
		if (Error)
		{
			return {};
		}
		const fs::path Source = fs::weakly_canonical(SourcePath, Error);
		const auto Relative = Source.lexically_relative(Root);
		if (Error || Relative.empty() || *Relative.begin() == L"..")
		{
			return {};
		}

		std::vector<fs::path> Files;
		for (fs::recursive_directory_iterator File(Root, Error), End; !Error && File != End; File.increment(Error))
		{
			if (File->is_regular_file(Error))
			{
				Files.push_back(File->path());
			}
		}
		if (Error || Files.empty())
		{
			return {};
		}

		std::sort(Files.begin(), Files.end());
		std::uint64_t Hash = 14695981039346656037ull;
		AddCacheBytes(Hash, Source.generic_string());
		AddCacheBytes(Hash, Entry);
		AddCacheBytes(Hash, Profile);
		AddCacheBytes(Hash, std::to_string(Flags));
		for (auto* Macro = Macros; Macro && Macro->Name; ++Macro)
		{
			AddCacheBytes(Hash, Macro->Name);
			AddCacheBytes(Hash, Macro->Definition ? Macro->Definition : "");
		}

		// All built-in shader includes live under this root. Invalidate on any input change.
		std::array<char, 16384> Buffer;
		for (const auto& File : Files)
		{
			AddCacheBytes(Hash, File.lexically_relative(Root).generic_string());
			std::ifstream Input(File, std::ios::binary);
			if (!Input)
			{
				return {};
			}
			while (Input.read(Buffer.data(), Buffer.size()) || Input.gcount())
			{
				AddCacheBytes(Hash, {Buffer.data(), static_cast<size_t>(Input.gcount())});
			}
			if (!Input.eof())
			{
				return {};
			}
		}

		const fs::path Directory = Root.parent_path() / L"Saved" / L"ShaderBytecode";
		fs::create_directories(Directory, Error);
		if (Error)
		{
			return {};
		}
		return Directory / (L"v1-" + std::to_wstring(Hash) + L".cso");
	}

	void SaveShaderBytecode(ID3DBlob* Bytecode, const fs::path& Path)
	{
		if (Path.empty())
		{
			return;
		}
		auto Temporary = Path;
		Temporary += L"." + std::to_wstring(GetCurrentProcessId()) + L"." +
			std::to_wstring(GetCurrentThreadId()) + L".tmp";
		if (SUCCEEDED(D3DWriteBlobToFile(Bytecode, Temporary.c_str(), TRUE)) &&
			MoveFileExW(Temporary.c_str(), Path.c_str(), MOVEFILE_REPLACE_EXISTING))
		{
			return;
		}
		std::error_code Error;
		fs::remove(Temporary, Error);
	}

	bool HasValidShaderBytecode(ID3DBlob& Bytecode)
	{
		constexpr size_t HeaderSize = 32;
		constexpr size_t SizeOffset = 24;
		const auto* Data = static_cast<const char*>(Bytecode.GetBufferPointer());
		if (Bytecode.GetBufferSize() < HeaderSize || std::memcmp(Data, "DXBC", 4) != 0)
		{
			return false;
		}
		std::uint32_t ContainerSize = 0;
		std::memcpy(&ContainerSize, Data + SizeOffset, sizeof(ContainerSize));
		if (ContainerSize != Bytecode.GetBufferSize())
		{
			return false;
		}
		ComPtr<ID3D12ShaderReflection> Reflection;
		return SUCCEEDED(D3DReflect(Data, ContainerSize, IID_PPV_ARGS(&Reflection)));
	}
}

LPVOID FShader::GetBufferPointer() const
{
	return ShaderCode->GetBufferPointer();
}

SIZE_T FShader::GetBufferSize() const
{
	return ShaderCode->GetBufferSize();
}

void FShader::BuildShaders(
	const wstring& InFileName,
	const string& InEntryFunName,
	const string& InShadersVersion,
	const D3D_SHADER_MACRO* InShaderMacro)
{
	ANALYSIS_HRESULT(CompileShaders(InFileName, InEntryFunName, InShadersVersion, InShaderMacro));
}

HRESULT FShader::CompileShaders(
	const wstring& InFileName,
	const string& InEntryFunName,
	const string& InShadersVersion,
	const D3D_SHADER_MACRO* InShaderMacro)
{
	wchar_t WStringFileName[1024] = { 0 };
	{
		char WToCBuff[1024] = { 0 };
		wchar_t_to_char(WToCBuff,1024,InFileName.c_str());

		char Buff[1024] = { 0 };
		char *FullPath = get_full_path(Buff,1024, WToCBuff);

		Engine_Log("Shader path: [%s]", FullPath);
	
		char_to_wchar_t(WStringFileName,1024,FullPath);
	}

	ComPtr<ID3DBlob> ErrorShaderMsg;
	ShaderCode.Reset();
	constexpr UINT CompileFlags =
#if _DEBUG
		D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#else
		0;
#endif
	const auto CachePath = GetShaderCachePath(WStringFileName, InEntryFunName, InShadersVersion, CompileFlags, InShaderMacro);
	if (!CachePath.empty() && SUCCEEDED(D3DReadFileToBlob(CachePath.c_str(), ShaderCode.GetAddressOf())) &&
		HasValidShaderBytecode(*ShaderCode.Get()))
	{
		return S_OK;
	}
	ShaderCode.Reset();
	HRESULT R = D3DCompileFromFile(WStringFileName,
		InShaderMacro,D3D_COMPILE_STANDARD_FILE_INCLUDE,
		InEntryFunName.c_str(), InShadersVersion.c_str(),
		CompileFlags,0,&ShaderCode,&ErrorShaderMsg);

	if (ErrorShaderMsg)
	{
		char* p = (char*)ErrorShaderMsg->GetBufferPointer();
		if (SUCCEEDED(R))
		{
			Engine_Log_Warning("%s", p);
		}
		else
		{
			Engine_Log_Error("%s", p);
		}
	}

	if (SUCCEEDED(R))
	{
		SaveShaderBytecode(ShaderCode.Get(), CachePath);
	}
	return R;
}
