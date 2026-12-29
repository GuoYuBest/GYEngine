#pragma once

#include "../../../../GameplayFramework/GameplayHud.h"
#include <Windows.h>
#include <d3d12.h>
#include <wrl/client.h>

class FGameplayHudRenderer
{
public:
	static constexpr DXGI_FORMAT TextureFormat = DXGI_FORMAT_R8G8B8A8_UNORM;

	HRESULT Prepare(const FGameplayHud& Hud, ID3D12Device& Device, ID3D12GraphicsCommandList& Commands,
		D3D12_CPU_DESCRIPTOR_HANDLE View, const RECT& Viewport);
	const RECT& GetScreenBounds() const { return ScreenBounds; }

private:
	Microsoft::WRL::ComPtr<ID3D12Resource> Texture;
	Microsoft::WRL::ComPtr<ID3D12Resource> Upload;
	RECT ScreenBounds{};
	std::vector<FHudElement> PreviousElements;
	RECT PreviousViewport{};
};
