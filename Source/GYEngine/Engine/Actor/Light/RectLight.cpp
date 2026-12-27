#include "RectLight.h"
#include "../../Component/Light/RectLightComponent.h"
#include "../../Core/Construction/MacroConstruction.h"

GRectLight::GRectLight()
{
	BUILD_OBJECT_PARAMETERS(, this);
	SetLightComponent(CreateObject<CRectLightComponent>(Param, new CRectLightComponent()));
}

void GRectLight::SetDimensions(float Width, float Height)
{
	auto* Component = static_cast<CRectLightComponent*>(const_cast<CLightComponent*>(GetLightComponent()));
	Component->SetDimensions(Width, Height);
}
