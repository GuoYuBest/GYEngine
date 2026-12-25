#pragma once
#include "../../DynamicMap/Core/DynamicMap.h"
#include "../../RenderTarget/Core/RenderTarget.h"

class FRenderBuffer :public FDynamicMap
{
	typedef FDynamicMap Super;

public:
	FRenderBuffer();

	virtual void Initialize(FGeometryMap* InGeometryMap, FDirectXPipelineState* InDirectXPipelineState, FRenderLayerManage* InRenderLayer);
	virtual void Initialize(int InWidth, int InHeight) override;

protected:
	virtual void BuildRenderTargetBuffer(ComPtr<ID3D12Resource>& OutResource);

protected:
	DXGI_FORMAT Format;
};