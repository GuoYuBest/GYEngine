#pragma once

#include "../../Engine/Interface/DirectXDeviceInterfece.h"

namespace MaterialEditor
{
	void Configure(ID3D12DescriptorHeap* Heap, UINT FirstDescriptor, UINT DescriptorStride);
	void Open(const std::string& Path);
	void ShowEditor();
	void ShowPreview();
	void Draw(float DeltaTime);
	void Shutdown();
}
