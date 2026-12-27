#pragma once
#include "../Core/DynamicMap.h"
#include "../../RenderTarget/ShadowMapRenderTarget.h"
#include <array>

struct FLight;

class FDynamicShadowMap final : public FDynamicMap
{
public:
	static constexpr UINT MaxLights = FShadowMapRenderTarget::DefaultSliceCount;
	static constexpr UINT CascadeCount = 3;
	static constexpr UINT MaxViews = MaxLights * CascadeCount;

	FDynamicShadowMap();
	~FDynamicShadowMap();

	void BeginFrame();
	void RegisterLight(float DeltaTime, FLight& Light, const FViewportInfo& ViewportInfo);
	void Draw(float DeltaTime) override;
	void BuildRenderTargetDescriptor();

private:
	struct FCascadeView
	{
		XMFLOAT4X4 Transform;
		XMFLOAT4 Transition;
	};

	struct FAdvancedShadowConstants
	{
		XMFLOAT4 CameraDepth;
		std::array<FCascadeView, MaxViews> Cascades;
	};
	static_assert(sizeof(FCascadeView) == 80);
	static_assert(sizeof(FAdvancedShadowConstants) == 16 + 80 * MaxViews);

	std::array<bool, MaxViews> SpotLightSlots = {};
	FAdvancedShadowConstants AdvancedConstants{};
	ComPtr<ID3D12Resource> AdvancedBuffer;
	void* MappedAdvancedConstants = nullptr;
	UINT LightCount = 0;
	UINT ViewCount = 0;
	bool bRequestedCascades = false;
};
