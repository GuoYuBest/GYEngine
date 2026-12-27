#include "DynamicShadowMap.h"
#include "../../Geometry/GeometryMap.h"
#include "../../RenderLayer/RenderLayer/OpaqueShadowRenderLayer.h"
#include "../../RootSignature/DirectXRootSignatureType.h"
#include "../../../../../../Component/Light/Core/LightConstantBuffer.h"
#include "../../../../../../Component/Light/Core/LightType.h"
#include "../../../../../../Config/EngineRenderConfig.h"
#include "../../../../../../Debug/Log/SimpleLog.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
	constexpr float DirectionalShadowDistance = 100.f;
	constexpr float MinimumDirectionalRadius = 100.f;
	constexpr float DirectionalCasterPadding = 100.f;
	constexpr float CascadedShadowFlag = 1.f;
	constexpr float SoftShadowFlag = 2.f;

	struct FDirectionalShadowCamera
	{
		BoundingFrustum Frustum;
		XMMATRIX InverseView;
		XMFLOAT4 Depth;
	};

	bool ReadDirectionalCamera(const FViewportInfo& ViewportInfo, FDirectionalShadowCamera& Camera)
	{
		const XMFLOAT4X4& CameraProjection = ViewportInfo.ProjectMatrix;
		const XMMATRIX ProjectionMatrix = XMLoadFloat4x4(&CameraProjection);
		if (CameraProjection._34 != 1.f || CameraProjection._44 != 0.f ||
			CameraProjection._11 <= 0.f || CameraProjection._22 <= 0.f ||
			XMMatrixIsNaN(ProjectionMatrix) || XMMatrixIsInfinite(ProjectionMatrix))
		{
			return false;
		}

		auto& CameraFrustum = Camera.Frustum;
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

		const XMMATRIX CameraView = XMLoadFloat4x4(&ViewportInfo.ViewMatrix);
		if (XMMatrixIsNaN(CameraView) || XMMatrixIsInfinite(CameraView))
		{
			return false;
		}
		XMVECTOR Determinant;
		Camera.InverseView = XMMatrixInverse(&Determinant, CameraView);
		const float ViewDeterminant = XMVectorGetX(Determinant);
		if (!std::isfinite(ViewDeterminant) || std::abs(ViewDeterminant) <= 1.e-8f ||
			XMMatrixIsNaN(Camera.InverseView) || XMMatrixIsInfinite(Camera.InverseView))
		{
			return false;
		}
		CameraFrustum.Far = Far;
		XMStoreFloat4(&Camera.Depth, XMMatrixTranspose(CameraView).r[2]);
		return true;
	}

	bool TryFitDirectionalShadow(const FDirectionalShadowCamera& Camera, FXMMATRIX LightBasis,
		UINT Width, UINT Height, float Near, float Far, float MinimumRadius,
		XMVECTOR& Eye, XMMATRIX& Projection)
	{
		const UINT MinDimension = (std::min)(Width, Height);
		if (MinDimension <= 1 || !(Far > Near))
		{
			return false;
		}
		const auto& CameraFrustum = Camera.Frustum;
		const float HorizontalSlope = (std::max)(std::abs(CameraFrustum.LeftSlope), std::abs(CameraFrustum.RightSlope));
		const float VerticalSlope = (std::max)(std::abs(CameraFrustum.BottomSlope), std::abs(CameraFrustum.TopSlope));
		const float HalfDepth = (Far - Near) * 0.5f;
		// 用视锥切片的包围半径保持正交投影大小，避免旋转相机时纹素比例随投影边界变化。
		const float ReceiverRadius = std::hypot(HorizontalSlope * Far, VerticalSlope * Far, HalfDepth);
		// 对齐最多移半个纹素。按最窄的纹素网格预留这一段距离。
		const float SnapMarginScale = 1.f - 1.f / static_cast<float>(MinDimension);
		const float Radius = (std::max)(MinimumRadius, ReceiverRadius / SnapMarginScale);
		const float Span = 2.f * Radius;
		const float Depth = Span + DirectionalCasterPadding;
		if (!std::isfinite(ReceiverRadius) || !std::isfinite(Depth))
		{
			return false;
		}

		const XMVECTOR CameraCenter = XMVectorSet(0.f, 0.f, Near + HalfDepth, 1.f);
		const XMVECTOR WorldCenter = XMVector3TransformCoord(CameraCenter, Camera.InverseView);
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

	XMFLOAT4X4 BuildShadowTransform(const FViewportInfo& Viewport)
	{
		const XMMATRIX ToTexture(
			0.5f, 0.f, 0.f, 0.f,
			0.f, -0.5f, 0.f, 0.f,
			0.f, 0.f, 1.f, 0.f,
			0.5f, 0.5f, 0.f, 1.f);
		XMFLOAT4X4 Result;
		XMStoreFloat4x4(&Result, XMMatrixTranspose(XMLoadFloat4x4(&Viewport.ViewMatrix) *
			XMLoadFloat4x4(&Viewport.ProjectMatrix) * ToTexture));
		return Result;
	}

	FViewportInfo MakeShadowViewport(FXMVECTOR Eye, FXMVECTOR Direction, FXMVECTOR Up,
		FXMMATRIX Projection)
	{
		FViewportInfo ShadowViewport;
		XMStoreFloat4x4(&ShadowViewport.ViewMatrix, XMMatrixLookToLH(Eye, Direction, Up));
		XMStoreFloat4x4(&ShadowViewport.ProjectMatrix, Projection);
		XMStoreFloat4(&ShadowViewport.ViewPosition, XMVectorSetW(Eye, 1.f));
		return ShadowViewport;
	}
}

FDynamicShadowMap::FDynamicShadowMap()
{
	CreateRenderTarget<FShadowMapRenderTarget>();
}

FDynamicShadowMap::~FDynamicShadowMap()
{
	if (MappedAdvancedConstants)
	{
		AdvancedBuffer->Unmap(0, nullptr);
	}
}

void FDynamicShadowMap::BuildRenderTargetDescriptor()
{
	SetSRVOffset(GeometryMap->GetDrawTexture2DResourcesNumber() + GeometryMap->GetDrawCubeMapResourcesNumber() + 1);
	BuildSRVOffset();
	RenderTarget->Initialize(Width, Height, DXGI_FORMAT_R24G8_TYPELESS);

	const CD3DX12_HEAP_PROPERTIES UploadHeap(D3D12_HEAP_TYPE_UPLOAD);
	const auto BufferDesc = CD3DX12_RESOURCE_DESC::Buffer((sizeof(FAdvancedShadowConstants) + 255) & ~size_t{255});
	const auto Device = GetD3D12Device();
	const D3D12_RANGE ReadRange = { 0, 0 };
	const HRESULT Result = Device->CreateCommittedResource(&UploadHeap, D3D12_HEAP_FLAG_NONE, &BufferDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(AdvancedBuffer.GetAddressOf()));
	if (FAILED(Result) || FAILED(AdvancedBuffer->Map(0, &ReadRange, &MappedAdvancedConstants)))
	{
		Engine_Log_Warning("Could not initialize cascaded shadow constants.");
		MappedAdvancedConstants = nullptr;
		AdvancedBuffer.Reset();
	}
	BeginFrame();
}

void FDynamicShadowMap::BeginFrame()
{
	LightCount = 0;
	ViewCount = 0;
	AdvancedConstants = {};

	const bool bEnableCascades = MappedAdvancedConstants &&
		FEngineRenderConfig::GetRenderConfig()->bEnableCascadedShadows;
	if (bRequestedCascades != bEnableCascades)
	{
		bRequestedCascades = bEnableCascades;
		static_cast<FShadowMapRenderTarget*>(RenderTarget.get())->SetSliceCount(
			bEnableCascades ? MaxViews : FShadowMapRenderTarget::DefaultSliceCount);
	}
}

void FDynamicShadowMap::RegisterLight(float DeltaTime, FLight& Light, const FViewportInfo& ViewportInfo)
{
	const auto* Target = static_cast<FShadowMapRenderTarget*>(RenderTarget.get());
	if (LightCount >= MaxLights || !Target->IsReady() || ViewCount >= Target->GetSliceCount())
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

	const FEngineRenderConfig* Config = FEngineRenderConfig::GetRenderConfig();
	const UINT BaseView = 1 + GeometryMap->GetDynamicReflectionViewportNum();
	Light.ShadowIndex = static_cast<int>(ViewCount);
	Light.Padding = Config->bEnableSoftShadows ? SoftShadowFlag : 0.f;
	const auto AddView = [&](const FViewportInfo& ShadowViewport)
	{
		GeometryMap->UpdateViewportConstants(DeltaTime, ShadowViewport, BaseView + ViewCount);
		SpotLightSlots[ViewCount++] = bSpot;
	};

	if (bSpot)
	{
		const XMMATRIX Projection = XMMatrixPerspectiveFovLH(2.f * Light.ConicalOuterCorner, 1.f,
			(std::min)(0.1f, Light.EndAttenuation * 0.05f), Light.EndAttenuation);
		const auto View = MakeShadowViewport(XMLoadFloat3(&Light.Position), Direction, Up, Projection);
		Light.ShadowTransform = BuildShadowTransform(View);
		AddView(View);
		++LightCount;
		return;
	}

	const XMMATRIX LightBasis = XMMatrixLookToLH(XMVectorZero(), Direction, Up);
	FDirectionalShadowCamera Camera;
	const bool bValidCamera = ReadDirectionalCamera(ViewportInfo, Camera);
	if (bRequestedCascades && bValidCamera && ViewCount + CascadeCount <= Target->GetSliceCount())
	{
		std::array<FViewportInfo, CascadeCount> CascadeViewports;
		std::array<FCascadeView, CascadeCount> Cascades;
		const float Near = Camera.Frustum.Near;
		const float Far = Camera.Frustum.Far;
		float SliceNear = Near;
		float PreviousEnd = Near;
		bool bValidCascades = true;
		for (UINT Index = 0; Index < CascadeCount; ++Index)
		{
			const float Fraction = static_cast<float>(Index + 1) / CascadeCount;
			const float Logarithmic = Near * std::pow(Far / Near, Fraction);
			const float Uniform = Near + (Far - Near) * Fraction;
			const float End = Index + 1 == CascadeCount ? Far : 0.6f * Logarithmic + 0.4f * Uniform;
			const float BlendStart = End - 0.12f * (End - PreviousEnd);

			XMVECTOR Eye;
			XMMATRIX Projection;
			if (!TryFitDirectionalShadow(Camera, LightBasis, Width, Height, SliceNear, End, 1.f, Eye, Projection))
			{
				bValidCascades = false;
				break;
			}
			CascadeViewports[Index] = MakeShadowViewport(Eye, Direction, Up, Projection);
			Cascades[Index].Transform = BuildShadowTransform(CascadeViewports[Index]);
			Cascades[Index].Transition = XMFLOAT4(End, BlendStart, 0.f, 0.f);
			SliceNear = BlendStart;
			PreviousEnd = End;
		}

		if (bValidCascades)
		{
			Light.Padding += CascadedShadowFlag;
			Light.ShadowTransform = Cascades.front().Transform;
			AdvancedConstants.CameraDepth = Camera.Depth;
			for (UINT Index = 0; Index < CascadeCount; ++Index)
			{
				AdvancedConstants.Cascades[ViewCount] = Cascades[Index];
				AddView(CascadeViewports[Index]);
			}
			++LightCount;
			return;
		}
	}

	XMVECTOR Eye;
	XMMATRIX Projection;
	if (!bValidCamera || !TryFitDirectionalShadow(Camera, LightBasis, Width, Height,
			Camera.Frustum.Near, Camera.Frustum.Far, MinimumDirectionalRadius, Eye, Projection))
	{
		Eye = XMVectorScale(Direction, -MinimumDirectionalRadius);
		constexpr float Span = 2.f * MinimumDirectionalRadius;
		Projection = XMMatrixOrthographicLH(Span, Span, 0.f, Span);
	}
	const auto View = MakeShadowViewport(Eye, Direction, Up, Projection);
	Light.ShadowTransform = BuildShadowTransform(View);
	AddView(View);
	++LightCount;
}

void FDynamicShadowMap::Draw(float DeltaTime)
{
	const auto* Target = static_cast<FShadowMapRenderTarget*>(RenderTarget.get());
	auto CommandList = GetGraphicsCommandList();
	if (ViewCount > 0)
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
		for (UINT Index = 0; Index < ViewCount; ++Index)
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
	if (MappedAdvancedConstants)
	{
		std::memcpy(MappedAdvancedConstants, &AdvancedConstants, sizeof(AdvancedConstants));
	}
	// No light carries the cascade flag when this upload buffer is unavailable.
	CommandList->SetGraphicsRootConstantBufferView(Signature_AdvancedShadows,
		AdvancedBuffer ? AdvancedBuffer->GetGPUVirtualAddress() : GeometryMap->GetViewportGPUVirtualAddress());
}
