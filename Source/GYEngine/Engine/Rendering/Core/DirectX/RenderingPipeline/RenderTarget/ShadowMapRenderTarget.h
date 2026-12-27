#pragma once
#include "Core/RenderTarget.h"

class FShadowMapRenderTarget final : public FRenderTarget
{
public:
	static constexpr UINT DefaultSliceCount = 2;

	void Initialize(UINT InWidth, UINT InHeight, DXGI_FORMAT InFormat) override;
	bool IsReady() const { return RenderTargetMap && DepthViews; }
	bool SetSliceCount(UINT Count);
	UINT GetSliceCount() const { return SliceCount; }
	D3D12_CPU_DESCRIPTOR_HANDLE GetDepthView(UINT Slice) const;

private:
	void BuildRenderTargetMap() override;
	void BuildSRVDescriptors() override;
	bool CreateResources(UINT Count);

	UINT SliceCount = DefaultSliceCount;
	ComPtr<ID3D12DescriptorHeap> DepthViews;
};
