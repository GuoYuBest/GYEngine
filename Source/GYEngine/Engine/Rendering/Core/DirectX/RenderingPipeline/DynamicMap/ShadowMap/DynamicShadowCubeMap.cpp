#include "DynamicShadowCubeMap.h"
#include "DynamicShadowMap.h"
#include "../../Geometry/GeometryMap.h"
#include "../../RenderLayer/RenderLayer/OpaqueShadowRenderLayer.h"
#include "../../RootSignature/DirectXRootSignatureType.h"
#include "../../../../../../Component/Light/Core/LightConstantBuffer.h"
#include "../../../../../../Config/EngineRenderConfig.h"
#include "../../../../../../Debug/Log/SimpleLog.h"
#include <algorithm>

FDynamicShadowCubeMap::FDynamicShadowCubeMap()
{
	RenderTarget = std::make_shared<FCubeMapRenderTarget>(MaxLights);
}

UINT FDynamicShadowCubeMap::GetFirstView() const
{
	return 1 + GeometryMap->GetDynamicReflectionViewportNum() + FDynamicShadowMap::MaxViews;
}

void FDynamicShadowCubeMap::BuildRenderTargetDescriptor()
{
	SetSRVOffset(GeometryMap->GetDrawTexture2DResourcesNumber() + GeometryMap->GetDrawCubeMapResourcesNumber() + 2);
	BuildSRVOffset();

	const D3D12_DESCRIPTOR_HEAP_DESC HeapDesc = {
		D3D12_DESCRIPTOR_HEAP_TYPE_RTV, FaceCount * MaxLights, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0
	};
	const auto Device = GetD3D12Device();
	const HRESULT Result = Device->CreateDescriptorHeap(&HeapDesc, IID_PPV_ARGS(RenderViews.ReleaseAndGetAddressOf()));
	if (SUCCEEDED(Result))
	{
		auto* Target = static_cast<FCubeMapRenderTarget*>(RenderTarget.get());
		for (UINT Slice = 0; Slice < FaceCount * MaxLights; ++Slice)
		{
			Target->GetCPURenderTargetView(Slice) = CD3DX12_CPU_DESCRIPTOR_HANDLE(
				RenderViews->GetCPUDescriptorHandleForHeapStart(), Slice, GetDescriptorHandleIncrementSizeByRTV());
		}
	}
	else
	{
		Engine_Log_Warning("Could not allocate point shadow views (0x%08X).", static_cast<UINT>(Result));
	}

	RenderTarget->Initialize(Width, Height, DXGI_FORMAT_R32_FLOAT);
}

void FDynamicShadowCubeMap::BuildDepthStencil()
{
	const D3D12_DESCRIPTOR_HEAP_DESC HeapDesc = {
		D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0
	};
	const auto Device = GetD3D12Device();
	HRESULT Result = Device->CreateDescriptorHeap(&HeapDesc, IID_PPV_ARGS(DepthView.ReleaseAndGetAddressOf()));
	if (SUCCEEDED(Result))
	{
		const auto Desc = CD3DX12_RESOURCE_DESC::Tex2D(DXGI_FORMAT_D24_UNORM_S8_UINT, Width, Height, 1, 1,
			1, 0, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);
		const CD3DX12_HEAP_PROPERTIES Heap(D3D12_HEAP_TYPE_DEFAULT);
		const CD3DX12_CLEAR_VALUE Clear(DXGI_FORMAT_D24_UNORM_S8_UINT, 1.f, 0);
		Result = Device->CreateCommittedResource(&Heap, D3D12_HEAP_FLAG_NONE, &Desc,
			D3D12_RESOURCE_STATE_DEPTH_WRITE, &Clear, IID_PPV_ARGS(DepthStencilBuffer.ReleaseAndGetAddressOf()));
	}
	if (FAILED(Result))
	{
		Engine_Log_Warning("Could not allocate point shadow depth (0x%08X).", static_cast<UINT>(Result));
		return;
	}

	DSVDes = CD3DX12_CPU_DESCRIPTOR_HANDLE(DepthView->GetCPUDescriptorHandleForHeapStart());
	Device->CreateDepthStencilView(DepthStencilBuffer.Get(), nullptr, DSVDes);
}

void FDynamicShadowCubeMap::RegisterLight(float DeltaTime, FLight& Light)
{
	if (LightCount >= MaxLights || Light.EndAttenuation <= 0.001f ||
		!RenderViews || !DepthStencilBuffer || !RenderTarget->GetRenderTarget())
	{
		return;
	}

	const XMVECTOR Eye = XMLoadFloat3(&Light.Position);
	const FTmpViewportCapture Capture(fvector_3d(0.f));
	const XMMATRIX Projection = XMMatrixPerspectiveFovLH(XM_PIDIV2, 1.f,
		(std::min)(0.1f, Light.EndAttenuation * 0.05f), Light.EndAttenuation);
	FViewportInfo Viewport;
	XMStoreFloat4x4(&Viewport.ProjectMatrix, Projection);
	// guoyu:点光源阴影的顶点和接收端使用同一远端距离归一化径向深度。
	XMStoreFloat4(&Viewport.ViewPosition, XMVectorSetW(Eye, Light.EndAttenuation));
	for (UINT Face = 0; Face < FaceCount; ++Face)
	{
		const auto& Direction = Capture.TargetPoint[Face];
		const auto& Up = Capture.UP[Face];
		const XMMATRIX View = XMMatrixLookToLH(Eye, XMVectorSet(Direction.x, Direction.y, Direction.z, 0.f),
			XMVectorSet(Up.x, Up.y, Up.z, 0.f));
		XMStoreFloat4x4(&Viewport.ViewMatrix, View);
		GeometryMap->UpdateViewportConstants(DeltaTime, Viewport, GetFirstView() + LightCount * FaceCount + Face);
	}
	Light.ShadowIndex = static_cast<int>(LightCount++);
	Light.Padding = FEngineRenderConfig::GetRenderConfig()->bEnablePointShadowFiltering ? 4.f : 0.f;
}

void FDynamicShadowCubeMap::PreDraw(float DeltaTime)
{
	auto CommandList = GetGraphicsCommandList();
	if (LightCount > 0)
	{
		auto* Target = static_cast<FCubeMapRenderTarget*>(RenderTarget.get());
		auto* Resource = Target->GetRenderTarget();
		const auto Begin = CD3DX12_RESOURCE_BARRIER::Transition(Resource,
			D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
		CommandList->ResourceBarrier(1, &Begin);
		const auto Viewport = Target->GetViewport();
		const auto Scissor = Target->GetScissorRect();
		CommandList->RSSetViewports(1, &Viewport);
		CommandList->RSSetScissorRects(1, &Scissor);

		const UINT FirstView = GetFirstView();
		const UINT BufferStride = GeometryMap->GetViewportConstantBufferByteSize();
		const auto BufferBase = GeometryMap->GetViewportGPUVirtualAddress();
		for (UINT Slice = 0; Slice < LightCount * FaceCount; ++Slice)
		{
			const auto TargetView = Target->GetCPURenderTargetView(Slice);
			CommandList->ClearRenderTargetView(TargetView, DirectX::Colors::White, 0, nullptr);
			CommandList->ClearDepthStencilView(DSVDes, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL,
				1.f, 0, 0, nullptr);
			CommandList->OMSetRenderTargets(1, &TargetView, false, &DSVDes);
			CommandList->SetGraphicsRootConstantBufferView(Signature_Viewport,
				BufferBase + (FirstView + Slice) * BufferStride);
			FOpaqueShadowRenderLayer::DrawCasters(*RenderLayer, DeltaTime, PointLightShadow, PointLightShadowSkinned);
		}
		const auto End = CD3DX12_RESOURCE_BARRIER::Transition(Resource,
			D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
		CommandList->ResourceBarrier(1, &End);
	}
	CommandList->SetGraphicsRootDescriptorTable(Signature_ShadowCubeMap, RenderTarget->GetGPUSRVOffset());
}
