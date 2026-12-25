#pragma once
#include "../Core/RenderLayer.h"

class FOpaqueShadowRenderLayer :public FRenderLayer
{
	typedef FRenderLayer Super;
public:
	FOpaqueShadowRenderLayer();

	virtual void Draw(float DeltaTime);

	virtual int GetRenderLayerType() const { return 8; }

	virtual void BuildPSO();

	virtual void ResetPSO();
	virtual void ResetPSO(EPipelineState InPipelineState);

	static void DrawCasters(FRenderLayerManage& Layers, float DeltaTime,
		EPipelineState StaticState, EPipelineState SkinnedState);

private:
	void BuildVariants(const wchar_t* ShaderName, bool bPoint);
	void BuildStates(bool bPoint, bool bSkinned);
};
