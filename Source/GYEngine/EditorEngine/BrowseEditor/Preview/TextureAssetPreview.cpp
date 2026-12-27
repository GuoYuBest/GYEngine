#include "TextureAssetPreview.h"
#include "../../../Engine/Mesh/Core/Material/MaterialConstantBuffer.h"
#include "../../../Engine/Rendering/DirectX12/DDSTextureLoader.h"
#include "Core/ImportedAsset.h"

namespace
{
	// The UI already draws to display-encoded UNORM. Preserve sRGB texel values when sampling there.
	DXGI_FORMAT GetDisplayFormat(DXGI_FORMAT Format)
	{
		switch (Format)
		{
		case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return DXGI_FORMAT_R8G8B8A8_UNORM;
		case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8A8_UNORM;
		case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8X8_UNORM;
		case DXGI_FORMAT_BC1_UNORM_SRGB: return DXGI_FORMAT_BC1_UNORM;
		case DXGI_FORMAT_BC2_UNORM_SRGB: return DXGI_FORMAT_BC2_UNORM;
		case DXGI_FORMAT_BC3_UNORM_SRGB: return DXGI_FORMAT_BC3_UNORM;
		case DXGI_FORMAT_BC7_UNORM_SRGB: return DXGI_FORMAT_BC7_UNORM;
		default: return Format;
		}
	}

	bool CanSampleTextureFormat(ID3D12Device& Device, DXGI_FORMAT Format)
	{
		D3D12_FEATURE_DATA_FORMAT_SUPPORT Support{ Format };
		return SUCCEEDED(Device.CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT, &Support, sizeof(Support))) &&
			(Support.Support1 & D3D12_FORMAT_SUPPORT1_SHADER_SAMPLE);
	}

	void CreateTextureView(ID3D12Device& Device, ID3D12Resource* Resource, DXGI_FORMAT Format,
		UINT MipLevels, D3D12_CPU_DESCRIPTOR_HANDLE Srv)
	{
		D3D12_SHADER_RESOURCE_VIEW_DESC ViewDesc{};
		ViewDesc.Format = Format;
		ViewDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
		ViewDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		ViewDesc.Texture2D.MipLevels = MipLevels;
		Device.CreateShaderResourceView(Resource, &ViewDesc, Srv);
	}
}

bool FTextureAssetPreview::Load(const std::string& Path, std::string& Error, bool bRequire2D)
{
	Error.clear();
	if (Texture)
	{
		Error = "This preview already has a texture.";
		return false;
	}

	std::vector<uint8_t> Payload;
	bool bCube = false;
	if (!ImportedAsset::Read(std::filesystem::path(Path), ImportedAsset::EType::Dds, Payload) ||
		!DirectX::ValidateDDSTextureData(Payload.data(), Payload.size(), bCube))
	{
		Error = "Could not read the DDS texture from this asset.";
		return false;
	}
	if (bRequire2D && bCube)
	{
		Error = "The material preview requires a 2D texture.";
		return false;
	}

	const auto Device = GetD3D12Device();
	const auto Commands = GetGraphicsCommandList();
	if (!Device || !Commands ||
		FAILED(DirectX::CreateDDSTextureFromMemory12(Device.Get(), Commands.Get(), Payload.data(), Payload.size(), Texture, Upload)))
	{
		Error = "Could not upload the texture for preview.";
		return false;
	}

	UploadFence = GetCurrentFenceIndex() + 1;
	const auto Desc = Texture->GetDesc();
	Width = static_cast<unsigned>(Desc.Width);
	Height = Desc.Height;
	bIsCube = bCube;
	return true;
}

bool FTextureAssetPreview::ShowFace(unsigned Face, D3D12_CPU_DESCRIPTOR_HANDLE Srv, std::string& Error)
{
	Error.clear();
	const auto Device = GetD3D12Device();
	if (!Texture || !Device || !Srv.ptr || Face >= (bIsCube ? 6u : 1u))
	{
		Error = "This texture face is unavailable.";
		return false;
	}

	ReleaseCompletedUpload();

	const auto SourceDesc = Texture->GetDesc();
	if (DisplayFormat == DXGI_FORMAT_UNKNOWN)
	{
		const DXGI_FORMAT Format = GetDisplayFormat(SourceDesc.Format);
		if (!CanSampleTextureFormat(*Device.Get(), Format))
		{
			Error = "This GPU cannot sample the texture's preview format.";
			return false;
		}
		DisplayFormat = Format;
	}

	ID3D12Resource* ViewResource = Texture.Get();
	if (bIsCube || DisplayFormat != SourceDesc.Format)
	{
		if ((!DisplayCopy || CopiedFace != Face) && !CopyForDisplay(*Device.Get(), Face, Error))
		{
			return false;
		}
		ViewResource = DisplayCopy.Get();
	}

	CreateTextureView(*Device.Get(), ViewResource, DisplayFormat, SourceDesc.MipLevels, Srv);
	return true;
}

bool FTextureAssetPreview::ShowMaterialTexture(D3D12_CPU_DESCRIPTOR_HANDLE Srv, bool& bNeedsSrgbDecode,
	std::string& Error)
{
	Error.clear();
	bNeedsSrgbDecode = false;
	const auto Device = GetD3D12Device();
	if (!Texture || !Device || !Srv.ptr || bIsCube)
	{
		Error = "This material texture is unavailable.";
		return false;
	}

	ReleaseCompletedUpload();
	const auto SourceDesc = Texture->GetDesc();
	if (!CanSampleTextureFormat(*Device.Get(), SourceDesc.Format))
	{
		Error = "This GPU cannot sample the material texture format.";
		return false;
	}
	CreateTextureView(*Device.Get(), Texture.Get(), SourceDesc.Format, SourceDesc.MipLevels, Srv);
	bNeedsSrgbDecode = FMaterialConstantBuffer::NeedsSrgbDecode(SourceDesc.Format);
	return true;
}

void FTextureAssetPreview::ReleaseCompletedUpload()
{
	if (Upload)
	{
		const auto Fence = GetFence();
		if (Fence && Fence->GetCompletedValue() >= UploadFence)
		{
			Upload.Reset();
		}
	}
}

bool FTextureAssetPreview::CopyForDisplay(ID3D12Device& Device, unsigned Face, std::string& Error)
{
	const auto Commands = GetGraphicsCommandList();
	if (!Commands)
	{
		Error = "The preview command list is unavailable.";
		return false;
	}

	auto CopyDesc = Texture->GetDesc();
	CopyDesc.DepthOrArraySize = 1;
	CopyDesc.Format = DisplayFormat;
	if (!DisplayCopy)
	{
		const CD3DX12_HEAP_PROPERTIES Heap(D3D12_HEAP_TYPE_DEFAULT);
		if (FAILED(Device.CreateCommittedResource(&Heap, D3D12_HEAP_FLAG_NONE, &CopyDesc,
			D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&DisplayCopy))))
		{
			Error = "Could not allocate a 2D preview texture.";
			return false;
		}
	}

	// The ImGui shader samples a 2D view, so expose a cube face using a separate 2D texture.
	const D3D12_RESOURCE_BARRIER ToCopy[] = {
		CD3DX12_RESOURCE_BARRIER::Transition(Texture.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_SOURCE),
		CD3DX12_RESOURCE_BARRIER::Transition(DisplayCopy.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST)
	};
	Commands->ResourceBarrier(_countof(ToCopy), ToCopy);
	for (UINT Mip = 0; Mip < CopyDesc.MipLevels; ++Mip)
	{
		const UINT Subresource = D3D12CalcSubresource(Mip, Face, 0, CopyDesc.MipLevels, 1);
		const CD3DX12_TEXTURE_COPY_LOCATION Source(Texture.Get(), Subresource);
		const CD3DX12_TEXTURE_COPY_LOCATION Dest(DisplayCopy.Get(), Mip);
		Commands->CopyTextureRegion(&Dest, 0, 0, 0, &Source, nullptr);
	}

	const D3D12_RESOURCE_BARRIER ToSample[] = {
		CD3DX12_RESOURCE_BARRIER::Transition(Texture.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE),
		CD3DX12_RESOURCE_BARRIER::Transition(DisplayCopy.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE)
	};
	Commands->ResourceBarrier(_countof(ToSample), ToSample);
	CopiedFace = Face;
	return true;
}
