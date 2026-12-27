#pragma once
#include "Core/RangeLight.h"
#include "RectLight.CodeReflection.h"

class GRectLight :public GRangeLight
{
	CODEREFLECTION()

public:
	GRectLight();
	void SetDimensions(float Width, float Height);
};
