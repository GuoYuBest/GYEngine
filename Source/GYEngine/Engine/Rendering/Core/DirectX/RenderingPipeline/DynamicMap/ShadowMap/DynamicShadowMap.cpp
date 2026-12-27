#include "DynamicShadowMap.h"
#include "../../Geometry/GeometryMap.h"
#include "../../RenderLayer/RenderLayer/OpaqueShadowRenderLayer.h"
#include "../../RootSignature/DirectXRootSignatureType.h"
#include "../../../../../../Component/Light/Core/LightConstantBuffer.h"
#include "../../../../../../Component/Light/Core/LightType.h"
#include <algorithm>
#include <cmath>

namespace
{
	constexpr float DirectionalShadowDistance = 100.f;
	constexpr float MinimumDirectionalRadius = 100.f;
	constexpr float DirectionalCasterPadding = 100.f;

	bool TryFitDirectionalShadow(const FViewportInfo& ViewportInfo, FXMMATRIX LightBasis,
		UINT Width, UINT Height, XMVECTOR& Eye, XMMATRIX& Projection)
	{
		const XMFLOAT4X4& CameraProjection = ViewportInfo.ProjectMatrix;
		const XMMATRIX ProjectionMatrix = XMLoadFloat4x4(&CameraProjection);
		const UINT MinDimension = (std::min)(Width, Height);
		if (MinDimension <= 1 || CameraProjection._34 != 1.f || CameraProjection._44 != 0.f ||
			CameraProjection._11 <= 0.f || CameraProjection._22 <= 0.f ||
			XMMatrixIsNaN(ProjectionMatrix) || XMMatrixIsInfinite(ProjectionMatrix))
		{
			return false;
		}

		BoundingFrustum CameraFrustum;
		BoundingFrustum::CreateFromMatrix(CameraFrustum, ProjectionMatrix);
		const float Near = CameraFrustum.Near;
		const float Far = (std::min)(CameraFrustum.Far, DirectionalShadowDistance);
		if (!std::isfinite(Near) || !std::isfinite(CameraFrustum.Far) || Near <= 0.f || Far <= Near ||
			!std::isfinite(CameraFrustum.LeftSlope) || !std::isfinite(CameraFrustum.RightSlope) ||
			!std::isfinite(CameraFrustum.BottomSlope) || !std::isfinite(CameraFrustum.TopSlope) ||
			CameraFrustum.LeftSlope >= CameraFrustum.RightSlope ||
			CameraFrustum.BottomSlope >= CameraFrustum.TopSlope)
		{
			return false;
		}

		const float HorizontalSlope = (std::max)(std::abs(CameraFrustum.LeftSlope), std::abs(CameraFrustum.RightSlope));
		const float VerticalSlope = (std::max)(std::abs(CameraFrustum.BottomSlope), std::abs(CameraFrustum.TopSlope));
		const float HalfDepth = (Far - Near) * 0.5f;
		// 用视锥切片的包围半径保持正交投影大小，避免旋转相机时纹素比例随投影边界变化。
		const float ReceiverRadius = std::hypot(HorizontalSlope * Far, VerticalSlope * Far, HalfDepth);
		// 对齐最多移半个纹素。按最窄的纹素网格预留这一段距离。
		const float SnapMarginScale = 1.f - 1.f / static_cast<float>(MinDimension);
		const float Radius = (std::max)(MinimumDirectionalRadius, ReceiverRadius / SnapMarginScale);
		const float Span = 2.f * Radius;
		const float Depth = Span + DirectionalCasterPadding;
		if (!std::isfinite(ReceiverRadius) || !std::isfinite(Depth))
		{
			return false;
		}

		const XMMATRIX CameraView = XMLoadFloat4x4(&ViewportInfo.ViewMatrix);
		if (XMMatrixIsNaN(CameraView) || XMMatrixIsInfinite(CameraView))
		{
			return false;
		}
		XMVECTOR Determinant;
		const XMMATRIX InverseView = XMMatrixInverse(&Determinant, CameraView);
		const float ViewDeterminant = XMVectorGetX(Determinant);
		if (!std::isfinite(ViewDeterminant) || std::abs(ViewDeterminant) <= 1.e-8f ||
			XMMatrixIsNaN(InverseView) || XMMatrixIsInfinite(InverseView))
		{
			return false;
		}

		const XMVECTOR CameraCenter = XMVectorSet(0.f, 0.f, Near + HalfDepth, 1.f);
		const XMVECTOR WorldCenter = XMVector3TransformCoord(CameraCenter, InverseView);
		const XMVECTOR LightCenter = XMVector3TransformCoord(WorldCenter, LightBasis);
		const float TexelWidth = Span / static_cast<float>(Width);
		const float TexelHeight = Span / static_cast<float>(Height);
		const float DepthStep = Span / static_cast<float>(MinDimension);
		const float CenterX = std::round(XMVectorGetX(LightCenter) / TexelWidth) * TexelWidth;
		const float CenterY = std::round(XMVectorGetY(LightCenter) / TexelHeight) * TexelHeight;
		const float CenterZ = std::round(XMVectorGetZ(LightCenter) / DepthStep) * DepthStep;
		// 沿光线反方向留出深度余量，画面外但能投影到可见表面的物体也可写入阴影图。
		const XMVECTOR EyeInLight = XMVectorSet(
			CenterX, CenterY, CenterZ - Radius - DirectionalCasterPadding, 1.f);
		const XMVECTOR FittedEye = XMVector3TransformCoord(EyeInLight, XMMatrixTranspose(LightBasis));
		if (XMVector3IsNaN(FittedEye) || XMVector3IsInfinite(FittedEye))
		{
			return false;
		}

		Eye = FittedEye;
		Projection = XMMatrixOrthographicLH(Span, Span, 0.f, Depth);
		return true;
	}
}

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

void FDynamicShadowMap::RegisterLight(float DeltaTime, FLight& Light, const FViewportInfo& ViewportInfo)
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

	XMVECTOR Eye;
	XMMATRIX Projection;
	if (bSpot)
	{
		Eye = XMLoadFloat3(&Light.Position);
		Projection = XMMatrixPerspectiveFovLH(2.f * Light.ConicalOuterCorner, 1.f,
			(std::min)(0.1f, Light.EndAttenuation * 0.05f), Light.EndAttenuation);
	}
	else
	{
		const XMMATRIX LightBasis = XMMatrixLookToLH(XMVectorZero(), Direction, Up);
		if (!TryFitDirectionalShadow(ViewportInfo, LightBasis, Width, Height, Eye, Projection))
		{
			Eye = XMVectorScale(Direction, -MinimumDirectionalRadius);
			constexpr float Span = 2.f * MinimumDirectionalRadius;
			Projection = XMMatrixOrthographicLH(Span, Span, 0.f, Span);
		}
	}
	const XMMATRIX View = XMMatrixLookToLH(Eye, Direction, Up);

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
