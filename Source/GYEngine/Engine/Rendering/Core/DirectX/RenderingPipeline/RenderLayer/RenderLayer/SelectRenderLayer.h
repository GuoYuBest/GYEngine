#pragma once
#include "../Core/RenderLayer.h"

class FSelectRenderLayer :public FRenderLayer
{
	typedef FRenderLayer Super;
public:
	FSelectRenderLayer();

	void Draw(float DeltaTime) override;
	void DrawObject(float DeltaTime, std::weak_ptr<FRenderingData>& RenderingData, ERenderingConditions Conditions) override;
	void BuildPSO() override;
	int GetRenderLayerType() const override { return 9; }

private:
	void BuildMaskPSO(EPipelineState State);
};
