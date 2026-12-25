#include "ParallelLight.h"
#include "../../Core/Construction/MacroConstruction.h"

GParallelLight::GParallelLight()
{
	BUILD_OBJECT_PARAMETERS(Type, this);
	SetLightComponent(CreateObject<CParallelLightComponent>(ParamType, new CParallelLightComponent()));
}

void GParallelLight::Tick(float DeltaTime)
{
	fvector_3d v3 = fvector_3d();

	v3.y -= DeltaTime * 30.f;

	//叠加
	SetRotation(v3);
}