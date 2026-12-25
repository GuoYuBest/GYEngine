#include "LightConstantBuffer.h"
#include "LightType.h"
#include "../../../Math/EngineMath.h"

FLightConstantBuffer::FLightConstantBuffer()
{
}

FLight::FLight()
	:LightIntensity(0.f, 0.f, 0.f)
	,StartAttenuation(1.f)
	,LightDirection(0.f, 0.f, 1.f)
	,EndAttenuation(10.f)
	,Position(0.f, 0.f, 0.f)
	,LightType((int)ELightType::DirectionalLight)
	,ConicalInnerCorner(0.f)
	,ConicalOuterCorner(0.f)
	,ShadowIndex(-1)
	,Padding(0.f)
	,ShadowTransform(EngineMath::IdentityMatrix4x4())
{

}
