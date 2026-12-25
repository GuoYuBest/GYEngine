#include "DynamicShadowMap.h"
#include "../../Geometry/GeometryMap.h"
#include "../../RenderLayer/RenderLayer/OpaqueShadowRenderLayer.h"
#include "../../RootSignature/DirectXRootSignatureType.h"
#include "../../../../../../Component/Light/Core/LightConstantBuffer.h"
#include "../../../../../../Component/Light/Core/LightType.h"
#include <algorithm>
#include <cmath>

FDynamicShadowMap::FDynamicShadowMap()
{
	CreateRenderTarget<FShadowMapRenderTarget>();
}

void FDynamicShadowMap::BuildRenderTargetDescriptor()
{
	SetSRVOffset(GeometryMap->GetDrawTexture2DResourcesNumber() + GeometryMap->GetDrawCubeMapResourcesNumber() + 1);
	BuildSRVOffset();
	RenderTarget->Initialize(Width, Height, DXGI_FORMAT_R24G8_TYPELESS);
}

void FDynamicShadowMap::RegisterLight(float DeltaTime, FLight& Light)
{
	const auto* Target = static_cast<FShadowMapRenderTarget*>(RenderTarget.get());
	if (LightCount >= MaxLights || !Target->IsReady())
	{
		return;
	}

	const XMVECTOR RawDirection = XMLoadFloat3(&Light.LightDirection);
	const float LengthSquared = XMVectorGetX(XMVector3LengthSq(RawDirection));
	if (!std::isfinite(LengthSquared) || LengthSquared <= 1.e-8f)
	{
		return;
	}
	const XMVECTOR Direction = XMVector3Normalize(RawDirection);
	const XMVECTOR Up = std::abs(XMVectorGetY(Direction)) < 0.99f
		? XMVectorSet(0.f, 1.f, 0.f, 0.f) : XMVectorSet(1.f, 0.f, 0.f, 0.f);

	// guoyu:聚光灯投影与光照共用前向方向、外锥角和有效范围。
	const bool bSpot = Light.LightType == ELightType::SpotLight;
	if (bSpot && (Light.EndAttenuation <= 0.001f || Light.ConicalOuterCorner <= 0.f))
	{
		return;
	}

	constexpr float DirectionalRadius = 100.f;
	const XMVECTOR Eye = bSpot ? XMLoadFloat3(&Light.Position) : XMVectorScale(Direction, -DirectionalRadius);
	const XMMATRIX View = XMMatrixLookToLH(Eye, Direction, Up);
	const XMMATRIX Projection = bSpot
		? XMMatrixPerspectiveFovLH(2.f * Light.ConicalOuterCorner, 1.f,
			(std::min)(0.1f, Light.EndAttenuation * 0.05f), Light.EndAttenuation)
		: XMMatrixOrthographicLH(2.f * DirectionalRadius, 2.f * DirectionalRadius, 0.f, 2.f * DirectionalRadius);

	const XMMATRIX ToTexture(
		0.5f, 0.f, 0.f, 0.f,
		0.f, -0.5f, 0.f, 0.f,
		0.f, 0.f, 1.f, 0.f,
		0.5f, 0.5f, 0.f, 1.f);
	XMStoreFloat4x4(&Light.ShadowTransform, XMMatrixTranspose(View * Projection * ToTexture));
	Light.ShadowIndex = static_cast<int>(LightCount);

	FViewportInfo ShadowViewport;
	XMStoreFloat4x4(&ShadowViewport.ViewMatrix, View);
	XMStoreFloat4x4(&ShadowViewport.ProjectMatrix, Projection);
	XMStoreFloat4(&ShadowViewport.ViewPosition, XMVectorSetW(Eye, 1.f));
	GeometryMap->UpdateViewportConstants(DeltaTime, ShadowViewport,
		1 + GeometryMap->GetDynamicReflectionViewportNum() + LightCount);
	SpotLightSlots[LightCount++] = bSpot;
}

void FDynamicShadowMap::Draw(float DeltaTime)
{
	const auto* Target = static_cast<FShadowMapRenderTarget*>(RenderTarget.get());
	auto CommandList = GetGraphicsCommandList();
	if (LightCount > 0)
	{
		auto* Resource = Target->GetRenderTarget();
		const auto Begin = CD3DX12_RESOURCE_BARRIER::Transition(Resource,
			D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
		CommandList->ResourceBarrier(1, &Begin);
		const auto Viewport = Target->GetViewport();
		const auto Scissor = Target->GetScissorRect();
		CommandList->RSSetViewports(1, &Viewport);
		CommandList->RSSetScissorRects(1, &Scissor);

		const UINT FirstShadowView = 1 + GeometryMap->GetDynamicReflectionViewportNum();
		const UINT BufferStride = GeometryMap->GetViewportConstantBufferByteSize();
		const auto BufferBase = GeometryMap->GetViewportGPUVirtualAddress();
		for (UINT Index = 0; Index < LightCount; ++Index)
		{
			const auto DepthView = Target->GetDepthView(Index);
			CommandList->ClearDepthStencilView(DepthView, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL,
				1.f, 0, 0, nullptr);
			CommandList->OMSetRenderTargets(0, nullptr, false, &DepthView);
			CommandList->SetGraphicsRootConstantBufferView(Signature_Viewport,
				BufferBase + (FirstShadowView + Index) * BufferStride);
			const bool bSpot = SpotLightSlots[Index];
			FOpaqueShadowRenderLayer::DrawCasters(*RenderLayer, DeltaTime,
				bSpot ? PerspectiveShadow : OrthogonalShadow,
				bSpot ? PerspectiveShadowSkinned : OrthogonalShadowSkinned);
		}
		const auto End = CD3DX12_RESOURCE_BARRIER::Transition(Resource,
			D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
		CommandList->ResourceBarrier(1, &End);
	}
	CommandList->SetGraphicsRootDescriptorTable(Signature_ShadowMap, RenderTarget->GetGPUSRVOffset());
}
