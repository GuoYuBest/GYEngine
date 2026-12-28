#include "RenderingTextureResourcesUpdate.h"

#include <filesystem>
#include <string_view>

namespace
{
	std::wstring GetImportedTextureKey(const std::filesystem::path& Path)
	{
		// The prefix separates packaged texture references from legacy filename stems.
		std::wstring Key = L"/" + Path.lexically_normal().generic_wstring();
		CharLowerBuffW(Key.data(), static_cast<DWORD>(Key.size()));
		return Key;
	}
}

FRenderingTextureResourcesUpdate::FRenderingTextureResourcesUpdate()
{
	memset(&ShaderResourceViewDesc, 0, sizeof(D3D12_SHADER_RESOURCE_VIEW_DESC));

	BuildParam();
}

void FRenderingTextureResourcesUpdate::LoadTextureResources(const wstring& InFilename)
{
	unique_ptr<FRenderingTexture> MyTexture = std::make_unique<FRenderingTexture>();
	MyTexture->Filename = InFilename;

	MyTexture->Name = std::filesystem::path(InFilename).stem().native();
	if (TexturesMapping.find(MyTexture->Name) != TexturesMapping.end())
	{
		return;
	}

	//读取DDS数据
	const HRESULT Result = CreateDDSTextureFromFile12(
		GetD3D12Device().Get(),
		GetGraphicsCommandList().Get(),
		MyTexture->Filename.c_str(),
		MyTexture->Data,
		MyTexture->UploadBuffer);

	if (FAILED(Result) || !MyTexture->Data)
	{
		Engine_Log_Warning("Could not load DDS texture: %ls", InFilename.c_str());
		return;
	}

	const std::wstring_view AssetRoot = L"/Asset/";
	const size_t AssetPosition = InFilename.find(AssetRoot);
	if (AssetPosition != std::wstring::npos)
	{
		auto RelativePath = std::filesystem::path(InFilename.substr(AssetPosition + AssetRoot.size()));
		RelativePath.replace_extension();
		MyTexture->AssetFilename = L"Texture'/Project/" +
			RelativePath.generic_wstring() + L"." + MyTexture->Name + L"'";
	}

	TexturesMapping[MyTexture->Name] = std::move(MyTexture);
}

bool FRenderingTextureResourcesUpdate::LoadImportedTexture(const std::wstring& InFilename,
	const std::wstring& InContentRelativePath, const std::vector<uint8_t>& InPayload)
{
	const std::wstring Key = GetImportedTextureKey(InContentRelativePath);
	if (TexturesMapping.find(Key) != TexturesMapping.end())
	{
		return false;
	}

	auto Texture = std::make_unique<FRenderingTexture>();
	Texture->Name = std::filesystem::path(InFilename).stem().native();
	Texture->Filename = InFilename;
	Texture->SimpleAssetFilename = InContentRelativePath;
	const HRESULT Result = CreateDDSTextureFromMemory12(GetD3D12Device().Get(),
		GetGraphicsCommandList().Get(), InPayload.data(), InPayload.size(), Texture->Data, Texture->UploadBuffer);
	if (FAILED(Result) || !Texture->Data)
	{
		return false;
	}

	TexturesMapping.emplace(Key, std::move(Texture));
	return true;
}

void FRenderingTextureResourcesUpdate::BuildTextureConstantBuffer(ID3D12DescriptorHeap* InHeap, int Offset)
{
	UINT DescriptorOffset = GetD3D12Device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	
	CD3DX12_CPU_DESCRIPTOR_HANDLE Handle(InHeap->GetCPUDescriptorHandleForHeapStart());
	Handle.Offset(Offset,DescriptorOffset);

	// D3D12 descriptor tables still need an initialized slot when no texture is cooked.
	if (TexturesMapping.empty())
	{
		auto NullView = ShaderResourceViewDesc;
		if (NullView.ViewDimension == D3D12_SRV_DIMENSION_TEXTURECUBE)
		{
			NullView.TextureCube.MipLevels = 1;
		}
		else
		{
			NullView.Texture2D.MipLevels = 1;
		}
		GetD3D12Device()->CreateShaderResourceView(nullptr, &NullView, Handle);
		return;
	}

	UINT Index = 0;
	for (auto &Tmp : TexturesMapping)
	{
		Tmp.second->RenderingTextureID = Index++;
		//根据类型初始化对应贴图
		ResetTextureByType(&Tmp.second);

		GetD3D12Device()->CreateShaderResourceView(
			Tmp.second->Data.Get(),
			&ShaderResourceViewDesc, Handle);

		Handle.Offset(1,DescriptorOffset);
	}
}

void FRenderingTextureResourcesUpdate::BuildParam()
{
	ShaderResourceViewDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	ShaderResourceViewDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	ShaderResourceViewDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
}

void FRenderingTextureResourcesUpdate::ResetTextureByType(std::unique_ptr<FRenderingTexture>* InTexture)
{
	//确定我们的格式
	ShaderResourceViewDesc.Format = (*InTexture)->Data->GetDesc().Format;

	//对信息详细注册
	switch (ShaderResourceViewDesc.ViewDimension)
	{
		case D3D12_SRV_DIMENSION_TEXTURE2D:
		{
			ShaderResourceViewDesc.Texture2D.MostDetailedMip = 0;
			ShaderResourceViewDesc.Texture2D.MipLevels = (*InTexture)->Data->GetDesc().MipLevels;
			ShaderResourceViewDesc.Texture2D.ResourceMinLODClamp = 0.f;
			ShaderResourceViewDesc.Texture2D.PlaneSlice = 0;
			break;
		}
		case D3D12_SRV_DIMENSION_TEXTURECUBE:
		{
			ShaderResourceViewDesc.TextureCube.MostDetailedMip = 0;
			ShaderResourceViewDesc.TextureCube.MipLevels = (*InTexture)->Data->GetDesc().MipLevels;
			ShaderResourceViewDesc.TextureCube.ResourceMinLODClamp = 0.f;
			break;
		}
	}
}

void FRenderingTextureResourcesUpdate::SetViewDimension(D3D12_SRV_DIMENSION InNewDimension)
{
	ShaderResourceViewDesc.ViewDimension = InNewDimension;
}

std::unique_ptr<FRenderingTexture>* FRenderingTextureResourcesUpdate::FindRenderingTexture(const std::string& InKey)
{
	if (!InKey.empty())
	{
		// Packaged textures use a Content-relative key, such as Texture/Brick.gy.
		try
		{
			const std::wstring PackageKey = GetImportedTextureKey(InKey);
			if (auto Imported = TexturesMapping.find(PackageKey); Imported != TexturesMapping.end())
			{
				return &Imported->second;
			}
		}
		catch (const std::filesystem::filesystem_error&)
		{
			return nullptr;
		}

		//宽字符转化
		const char* InString = InKey.c_str();
		wchar_t TexturePath[1024] = { 0 };

		char_to_wchar_t(TexturePath, 1024, InString);

		if (TexturesMapping.find(TexturePath) != TexturesMapping.end())//key
		{
			return &TexturesMapping[TexturePath];
		}
		else
		{
			for (auto& Tmp : TexturesMapping)
			{
				if (Tmp.second->Filename == TexturePath)//路径
				{
					return &Tmp.second;
				}

				if (Tmp.second->AssetFilename == TexturePath)//资源路径
				{
					return &Tmp.second;
				}

				if (Tmp.second->SimpleAssetFilename == TexturePath)//简单的资源路径
				{
					return &Tmp.second;
				}
			}
		}
	}

	return NULL;
}
