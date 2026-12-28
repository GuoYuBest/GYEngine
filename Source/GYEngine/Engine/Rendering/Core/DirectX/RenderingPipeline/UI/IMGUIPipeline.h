#pragma once
#include "../../../../../Interface/DirectXDeviceInterfece.h"
#include "imgui.h"

struct FIMGUIPipeline :public IDirectXDeviceInterfece_Struct
{
	static constexpr UINT PreviewDescriptorCount = 4;

	FIMGUIPipeline();

	HRESULT Initialize();

	void Draw(float DeltaTime, D3D12_CPU_DESCRIPTOR_HANDLE EditorTarget);

	void Shutdown();

protected:
	void Tick(float DeltaTime);

private:
	void UpdateDisplayScale();

	ImGuiStyle UnscaledStyle;
	UINT AppliedDpi = 0;
	ComPtr<ID3D12DescriptorHeap> DescriptorHeap;
};
