#include "SpotLightComponent.h"

CSpotLightComponent::CSpotLightComponent()
	:Super()
	, ConicalInnerCorner(30.f)
	, ConicalOuterCorner(60.f)
{
	LightType = ELightType::SpotLight;
}

void CSpotLightComponent::SetConicalInnerCorner(float InConicalInnerCorner)
{
	if (ConicalOuterCorner < InConicalInnerCorner)
	{
		ConicalOuterCorner = InConicalInnerCorner;
		ConicalInnerCorner = InConicalInnerCorner;
	}
	else
	{
		ConicalInnerCorner = InConicalInnerCorner;
	}
}

void CSpotLightComponent::SetConicalOuterCorner(float InConicalOuterCorner)
{
	if (ConicalInnerCorner > InConicalOuterCorner)
	{
		ConicalOuterCorner = InConicalOuterCorner;
		ConicalInnerCorner = InConicalOuterCorner;
	}
	else
	{
		ConicalOuterCorner = InConicalOuterCorner;
	}
}
