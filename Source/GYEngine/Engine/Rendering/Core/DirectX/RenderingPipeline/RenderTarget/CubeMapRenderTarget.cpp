#include "CubeMapRenderTarget.h"
#include "../../../../../Debug/EngineDebug.h"

FCubeMapRenderTarget::FCubeMapRenderTarget(UINT InCubeCount)
	:Super(), CubeCount(InCubeCount)
{
	CPURenderTargetView.resize(6 * CubeCount, CD3DX12_CPU_DESCRIPTOR_HANDLE(D3D12_CPU_DESCRIPTOR_HANDLE{}));
}

void FCubeMapRenderTarget::Initialize(UINT InWidth, UINT InHeight, DXGI_FORMAT InFormat)
{
	Super::Initialize(InWidth, InHeight, InFormat);

}

CD3DX12_CPU_DESCRIPTOR_HANDLE& FCubeMapRenderTarget::GetCPURenderTargetView(int Index)
{
	return CPURenderTargetView[Index];
}

void FCubeMapRenderTarget::BuildRenderTargetMap()
{
	D3D12_RESOURCE_DESC ResourceDesc;
	memset(&ResourceDesc,0,sizeof(ResourceDesc));

	ResourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	ResourceDesc.Alignment = 0;
	ResourceDesc.Width = Width;
	ResourceDesc.Height = Height;
	ResourceDesc.DepthOrArraySize = static_cast<UINT16>(CPURenderTargetView.size());
	ResourceDesc.MipLevels = 1;
	ResourceDesc.Format = Format;
	ResourceDesc.SampleDesc.Count = 1;
	ResourceDesc.SampleDesc.Quality = 0;
	ResourceDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
	ResourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

	CD3DX12_HEAP_PROPERTIES BufferProperties = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);
	
	const D3D12_RESOURCE_STATES InitialState = CubeCount == 1
		? D3D12_RESOURCE_STATE_COMMON : D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
	const CD3DX12_CLEAR_VALUE Clear(Format, DirectX::Colors::White);
	const HRESULT Result = GetD3D12Device()->CreateCommittedResource(
		&BufferProperties,
		D3D12_HEAP_FLAG_NONE,
		&ResourceDesc,
		InitialState,
		CubeCount == 1 ? nullptr : &Clear, IID_PPV_ARGS(RenderTargetMap.ReleaseAndGetAddressOf()));
	if (CubeCount == 1)
	{
		ANALYSIS_HRESULT(Result);
	}
	else if (FAILED(Result))
	{
		Engine_Log_Warning("Could not allocate point shadow maps (0x%08X).", static_cast<UINT>(Result));
	}
}

void FCubeMapRenderTarget::BuildRTVDescriptors()
{
	if (!RenderTargetMap)
	{
		return;
	}
	for (UINT i = 0; i < CPURenderTargetView.size(); ++i)
	{
		if (CPURenderTargetView[i].ptr == 0)
		{
			continue;
		}
		D3D12_RENDER_TARGET_VIEW_DESC RTVDesc = { };
		RTVDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
		RTVDesc.Format = Format;
		RTVDesc.Texture2DArray.MipSlice = 0;
		RTVDesc.Texture2DArray.PlaneSlice = 0;
		//MipSlice + ArraySlice * MipLevels
		RTVDesc.Texture2DArray.FirstArraySlice = i;
		RTVDesc.Texture2DArray.ArraySize = 1;

		GetD3D12Device()->CreateRenderTargetView(
			RenderTargetMap.Get(),
			&RTVDesc,
			CPURenderTargetView[i]);
	}
}

void FCubeMapRenderTarget::BuildSRVDescriptors()
{
	D3D12_SHADER_RESOURCE_VIEW_DESC SRVDesc = {};
	SRVDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	SRVDesc.Format = Format;
	if (CubeCount == 1)
	{
		SRVDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
		SRVDesc.TextureCube.MipLevels = 1;
	}
	else
	{
		SRVDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBEARRAY;
		SRVDesc.TextureCubeArray.MipLevels = 1;
		SRVDesc.TextureCubeArray.NumCubes = CubeCount;
	}

	GetD3D12Device()->CreateShaderResourceView(
		RenderTargetMap.Get(),
		&SRVDesc,
		CPUShaderResourceView);
}
