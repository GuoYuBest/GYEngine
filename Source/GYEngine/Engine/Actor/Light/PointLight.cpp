#include "PointLight.h"
#include "../../Component/Light/PointLightComponent.h"
#include "../../Core/Construction/MacroConstruction.h"

GPointLight::GPointLight()
	:Super()
{
	BUILD_OBJECT_PARAMETERS(, this);
	SetLightComponent(CreateObject<CPointLightComponent>(Param, new CPointLightComponent()));
	time = 0.f;
}

void GPointLight::Tick(float DeltaTime)
{
	if (!bAnimatePosition)
	{
		return;
	}
	time += DeltaTime;

	XMFLOAT3 v3 = GetPosition();
	if (!bHasAnimatedPosition || v3.x != LastAnimatedPositionX)
	{
		AuthoredPositionX = v3.x;
	}

	v3.x -= cos(time)* 0.3f;

	SetPosition(v3);
	LastAnimatedPositionX = v3.x;
	bHasAnimatedPosition = true;
}

void GPointLight::SetAnimatePosition(bool bInAnimatePosition)
{
	if (bAnimatePosition != bInAnimatePosition)
	{
		bHasAnimatedPosition = false;
	}
	bAnimatePosition = bInAnimatePosition;
}

float GPointLight::GetAuthoredPositionX(float PositionX) const
{
	return bHasAnimatedPosition && PositionX == LastAnimatedPositionX ? AuthoredPositionX : PositionX;
}
