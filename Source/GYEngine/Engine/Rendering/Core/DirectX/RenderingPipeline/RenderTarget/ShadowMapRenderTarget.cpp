#include "ShadowMapRenderTarget.h"
#include "../../../../../Debug/Log/SimpleLog.h"

void FShadowMapRenderTarget::Initialize(UINT InWidth, UINT InHeight, DXGI_FORMAT InFormat)
{
	FRenderTarget::Initialize(InWidth, InHeight, InFormat);
}

void FShadowMapRenderTarget::BuildRenderTargetMap()
{
	CreateResources(SliceCount);
}

bool FShadowMapRenderTarget::SetSliceCount(UINT Count)
{
	if (Count == SliceCount && IsReady())
	{
		return true;
	}
	if (!CreateResources(Count))
	{
		return false;
	}
	BuildSRVDescriptors();
	return true;
}

bool FShadowMapRenderTarget::CreateResources(UINT Count)
{
	const auto Desc = CD3DX12_RESOURCE_DESC::Tex2D(Format, Width, Height, static_cast<UINT16>(Count), 1,
		1, 0, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);
	const CD3DX12_HEAP_PROPERTIES Heap(D3D12_HEAP_TYPE_DEFAULT);
	const CD3DX12_CLEAR_VALUE Clear(DXGI_FORMAT_D24_UNORM_S8_UINT, 1.f, 0);
	auto Device = GetD3D12Device();
	ComPtr<ID3D12Resource> NewMap;
	const HRESULT Result = Device->CreateCommittedResource(&Heap, D3D12_HEAP_FLAG_NONE, &Desc,
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &Clear, IID_PPV_ARGS(NewMap.GetAddressOf()));
	if (FAILED(Result))
	{
		Engine_Log_Warning("Could not allocate planar shadow maps (0x%08X).", static_cast<UINT>(Result));
		return false;
	}

	const D3D12_DESCRIPTOR_HEAP_DESC HeapDesc = {
		D3D12_DESCRIPTOR_HEAP_TYPE_DSV, Count, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0
	};
	ComPtr<ID3D12DescriptorHeap> NewDepthViews;
	const HRESULT ViewResult = Device->CreateDescriptorHeap(&HeapDesc, IID_PPV_ARGS(NewDepthViews.GetAddressOf()));
	if (FAILED(ViewResult))
	{
		Engine_Log_Warning("Could not allocate planar shadow views (0x%08X).", static_cast<UINT>(ViewResult));
		return false;
	}

	// Publish the replacement only after both allocations succeed.
	RenderTargetMap = std::move(NewMap);
	DepthViews = std::move(NewDepthViews);
	SliceCount = Count;

	D3D12_DEPTH_STENCIL_VIEW_DESC ViewDesc = {};
	ViewDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	ViewDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DARRAY;
	ViewDesc.Texture2DArray.ArraySize = 1;
	for (UINT Slice = 0; Slice < SliceCount; ++Slice)
	{
		ViewDesc.Texture2DArray.FirstArraySlice = Slice;
		Device->CreateDepthStencilView(RenderTargetMap.Get(), &ViewDesc, GetDepthView(Slice));
	}
	return true;
}

D3D12_CPU_DESCRIPTOR_HANDLE FShadowMapRenderTarget::GetDepthView(UINT Slice) const
{
	return CD3DX12_CPU_DESCRIPTOR_HANDLE(DepthViews->GetCPUDescriptorHandleForHeapStart(),
		Slice, GetD3D12Device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV));
}

void FShadowMapRenderTarget::BuildSRVDescriptors()
{
	D3D12_SHADER_RESOURCE_VIEW_DESC Desc = {};
	Desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	Desc.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
	Desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
	Desc.Texture2DArray.MipLevels = 1;
	Desc.Texture2DArray.ArraySize = SliceCount;
	GetD3D12Device()->CreateShaderResourceView(RenderTargetMap.Get(), &Desc, CPUShaderResourceView);
}
