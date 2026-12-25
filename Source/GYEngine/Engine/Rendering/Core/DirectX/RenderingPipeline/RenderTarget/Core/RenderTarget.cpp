#include "RenderTarget.h"

FRenderTarget::FRenderTarget()
	:Width(256)
	, Height(256)
	, Format(DXGI_FORMAT_R8G8B8A8_UNORM)
{
	ResetViewport(Width, Height);
	ResetScissorRect(Width, Height);
}

void FRenderTarget::Initialize(UINT InWidth, UINT InHeight, DXGI_FORMAT InFormat)
{
	Width = InWidth;
	Height = InHeight;
	Format = InFormat;

	ResetViewport(Width, Height);
	ResetScissorRect(Width, Height);

	BuildRenderTargetMap();

	BuildSRVDescriptors();
	BuildRTVDescriptors();
}

void FRenderTarget::ResetRenderTarget(UINT InWidth, UINT InHeight)
{
	if (InWidth != Width || InHeight != Height)
	{
		Width = InWidth;
		Height = InHeight;

		BuildRenderTargetMap();

		BuildSRVDescriptors();
		BuildRTVDescriptors();
	}
}

void FRenderTarget::ResetViewport(UINT InWidth, UINT InHeight)
{
	Viewport =
	{
		0.0f,//TopLeftX
		0.0f,//TopLeftY
		(float)InWidth,//Width
		(float)InHeight,//Height
		0.0f,//MinDepth
		1.0f //MaxDepth
	};
}

void FRenderTarget::ResetScissorRect(UINT InWidth, UINT InHeight)
{
	ScissorRect =
	{
		0,//left
		0,//top
		(LONG)InWidth,//right
		(LONG)InHeight//bottom
	};
}
