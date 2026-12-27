#pragma once

#include "../../../Engine/EngineMinimal.h"
#include "Core/ImportedAsset.h"

namespace AssetPreviewEditor
{
	void Configure(D3D12_CPU_DESCRIPTOR_HANDLE CpuSrv, D3D12_GPU_DESCRIPTOR_HANDLE GpuSrv);
	void Open(const std::string& Path, ImportedAsset::EType Type);
	void Draw(float DeltaTime);
	void Shutdown();
}
