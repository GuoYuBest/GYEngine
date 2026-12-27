#pragma once
#include "../Core/DynamicMap.h"
#include "../../RenderTarget/ShadowMapRenderTarget.h"
#include <array>

struct FLight;

class FDynamicShadowMap final : public FDynamicMap
{
public:
	static constexpr UINT MaxLights = FShadowMapRenderTarget::SliceCount;

	FDynamicShadowMap();

	void BeginFrame() { LightCount = 0; }
	void RegisterLight(float DeltaTime, FLight& Light, const FViewportInfo& ViewportInfo);
	void Draw(float DeltaTime) override;
	void BuildRenderTargetDescriptor();

private:
	std::array<bool, MaxLights> SpotLightSlots = {};
	UINT LightCount = 0;
};
