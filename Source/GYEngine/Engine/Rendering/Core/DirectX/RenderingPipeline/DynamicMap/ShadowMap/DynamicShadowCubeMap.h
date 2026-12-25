#pragma once
#include "../Core/DynamicCubeMap.h"

struct FLight;

class FDynamicShadowCubeMap final : public FDynamicCubeMap
{
public:
	static constexpr UINT MaxLights = 2;
	static constexpr UINT FaceCount = 6;

	FDynamicShadowCubeMap();

	void BeginFrame() { LightCount = 0; }
	void RegisterLight(float DeltaTime, FLight& Light);
	void PreDraw(float DeltaTime) override;
	void BuildRenderTargetDescriptor() override;
	void BuildDepthStencil() override;

private:
	UINT GetFirstView() const;

	ComPtr<ID3D12DescriptorHeap> RenderViews;
	ComPtr<ID3D12DescriptorHeap> DepthView;
	UINT LightCount = 0;
};
