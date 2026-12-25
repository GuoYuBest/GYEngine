#include "Shader.h"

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
	HRESULT R = D3DCompileFromFile(WStringFileName,
		InShaderMacro,D3D_COMPILE_STANDARD_FILE_INCLUDE,
		InEntryFunName.c_str(), InShadersVersion.c_str(),
#if _DEBUG
		D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION
#else
0
#endif
		,0,&ShaderCode,&ErrorShaderMsg);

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

	return R;
}
