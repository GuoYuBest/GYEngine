#pragma once
#include "Core/RenderBuffer.h"

class FNoiseBuffer :public FRenderBuffer
{
	typedef FRenderBuffer Super;

public:
	FNoiseBuffer();

	virtual void Initialize(FGeometryMap* InGeometryMap, FDirectXPipelineState* InDirectXPipelineState, FRenderLayerManage* InRenderLayer);
	virtual void Initialize(int InWidth, int InHeight) override;

	void Draw(float DeltaTime);

	virtual void BuildDescriptors();
	virtual void BuildRenderTargetRTV();
	virtual void BuildSRVDescriptors();
	virtual void BuildRTVDescriptors();

	virtual void BuildUploadBuffer(const D3D12_RESOURCE_DESC& InResourceDesc,ComPtr<ID3D12Resource>& InResource);
	D3D12_SUBRESOURCE_DATA GetSubResourceData(XMCOLOR *InBuffer, int InWidth, int InHeight);
	void UpdateToDefaultResource(UINT NumSubResources,const D3D12_SUBRESOURCE_DATA &InSubResource, ComPtr<ID3D12Resource>& InResource);

protected:
	virtual void BuildRenderTargetBuffer(ComPtr<ID3D12Resource>& OutResource);

protected:
	ComPtr<ID3D12Resource> NoiseMapUploadBuffer;//噪波上传堆
};