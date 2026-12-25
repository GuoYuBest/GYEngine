#include "ParallelLight.h"
#include "../../Core/Construction/MacroConstruction.h"

GParallelLight::GParallelLight()
{
	BUILD_OBJECT_PARAMETERS(Type, this);
	SetLightComponent(CreateObject<CParallelLightComponent>(ParamType, new CParallelLightComponent()));
}
