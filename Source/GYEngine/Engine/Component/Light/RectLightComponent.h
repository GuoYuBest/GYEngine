#pragma once
#include "Core/RangeLightComponent.h"
#include "RectLightComponent.CodeReflection.h"

class CRectLightComponent :public CRangeLightComponent
{
	CODEREFLECTION()

public:
	CRectLightComponent();

	void SetDimensions(float Width, float Height);
	float GetHalfWidth() const;
	float GetHalfHeight() const;
	float GetRollRadians();

private:
	CVARIABLE(CodeType = Resources, Category = Lighting, Draggable)
	float Width;
	CVARIABLE(CodeType = Resources, Category = Lighting, Draggable)
	float Height;
};
