#pragma once

#include "../../Engine/Interface/DirectXDeviceInterfece.h"
#include <filesystem>

struct FMaterialAssetData;

namespace MaterialEditor
{
	void Configure(ID3D12DescriptorHeap* Heap, UINT FirstDescriptor, UINT DescriptorStride);
	void Open(const std::string& Path);
	bool LoadForAssignment(const std::filesystem::path& Path, FMaterialAssetData& Data, std::string& Error);
	void ShowEditor();
	void Draw(float DeltaTime);
	void Shutdown();
}
