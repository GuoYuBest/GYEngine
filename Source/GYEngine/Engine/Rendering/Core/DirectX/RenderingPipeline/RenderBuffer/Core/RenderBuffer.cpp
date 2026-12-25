#include "RenderBuffer.h"
#include "../../RenderTarget/BufferRenderTarget.h"

FRenderBuffer::FRenderBuffer()
{
	CreateRenderTarget<FBufferRenderTarget>();
}

void FRenderBuffer::Initialize(FGeometryMap* InGeometryMap, FDirectXPipelineState* InDirectXPipelineState, FRenderLayerManage* InRenderLayer)
{
	Super::Initialize(InGeometryMap, InDirectXPipelineState, InRenderLayer);

	//代理绑定
	if (FBufferRenderTarget* InRenderTarget = dynamic_cast<FBufferRenderTarget*>(RenderTarget.get()))
	{
		InRenderTarget->RenderTargetDelegate.Bind(this, &FRenderBuffer::BuildRenderTargetBuffer);
	}
}

void FRenderBuffer::Initialize(int InWidth, int InHeight)
{
	Super::Initialize(InWidth, InHeight);

	RenderTarget->Initialize(InWidth, InHeight, Format);
}

void FRenderBuffer::BuildRenderTargetBuffer(ComPtr<ID3D12Resource>& OutResource)
{

}
