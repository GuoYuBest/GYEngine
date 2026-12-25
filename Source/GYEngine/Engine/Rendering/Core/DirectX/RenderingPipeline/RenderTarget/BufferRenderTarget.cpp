#include "BufferRenderTarget.h"

void FBufferRenderTarget::Initialize(UINT InWidth, UINT InHeight, DXGI_FORMAT InFormat)
{
	Super::Initialize(InWidth, InHeight, InFormat);
}

FBufferRenderTarget::FBufferRenderTarget()
{

}

void FBufferRenderTarget::BuildRenderTargetMap()
{
	if (RenderTargetDelegate.IsBound())
	{
		RenderTargetDelegate.Execute(RenderTargetMap);
	}
}

void FBufferRenderTarget::BuildSRVDescriptors()
{

}

void FBufferRenderTarget::BuildRTVDescriptors()
{

}
