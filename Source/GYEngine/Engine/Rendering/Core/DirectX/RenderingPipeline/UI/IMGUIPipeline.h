#pragma once
#include "../../../../../Interface/DirectXDeviceInterfece.h"
#include "imgui.h"

struct FIMGUIPipeline :public IDirectXDeviceInterfece_Struct
{
	static constexpr UINT PreviewDescriptorCount = 4;

	FIMGUIPipeline();

	void Initialize(ID3D12DescriptorHeap* InHeap, UINT InOffset);

	void Draw(float DeltaTime, D3D12_CPU_DESCRIPTOR_HANDLE EditorTarget);

	void Shutdown();

protected:
	void Tick(float DeltaTime);

private:
	void UpdateDisplayScale();

	ImGuiStyle UnscaledStyle;
	UINT AppliedDpi = 0;
};
