#pragma once

#include "../../../Engine/EngineMinimal.h"

struct FBrowserAssetEntry;

namespace AssetPreviewEditor
{
	void Configure(D3D12_CPU_DESCRIPTOR_HANDLE CpuSrv, D3D12_GPU_DESCRIPTOR_HANDLE GpuSrv);
	void Open(const FBrowserAssetEntry& Asset);
	void Draw(float DeltaTime);
	void StopAudio();
	void Shutdown();
}
