#pragma once

#include "../../../Engine/Interface/DirectXDeviceInterfece.h"

class FTextureAssetPreview : private IDirectXDeviceInterfece_Struct
{
public:
	bool Load(const std::string& Path, std::string& Error, bool bRequire2D = false);
	bool ShowFace(unsigned Face, D3D12_CPU_DESCRIPTOR_HANDLE Srv, std::string& Error);
	bool ShowMaterialTexture(D3D12_CPU_DESCRIPTOR_HANDLE Srv, bool& bNeedsSrgbDecode, std::string& Error);

	unsigned GetWidth() const { return Width; }
	unsigned GetHeight() const { return Height; }
	bool IsCube() const { return bIsCube; }

private:
	void ReleaseCompletedUpload();
	bool CopyForDisplay(ID3D12Device& Device, unsigned Face, std::string& Error);

	ComPtr<ID3D12Resource> Texture;
	ComPtr<ID3D12Resource> Upload;
	ComPtr<ID3D12Resource> DisplayCopy;
	UINT64 UploadFence = 0;
	DXGI_FORMAT DisplayFormat = DXGI_FORMAT_UNKNOWN;
	unsigned Width = 0;
	unsigned Height = 0;
	unsigned CopiedFace = 0;
	bool bIsCube = false;
};
