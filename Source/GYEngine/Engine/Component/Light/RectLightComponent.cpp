#include "RectLightComponent.h"
#include <algorithm>
#include <cmath>

namespace
{
	float ClampRectLightSide(float Side)
	{
		return std::isfinite(Side) ? std::clamp(Side, 0.01f, 1000.f) : 1.f;
	}
}

CRectLightComponent::CRectLightComponent()
	:Width(3.f)
	,Height(2.f)
{
	LightType = ELightType::RectLight;
	SetEndAttenuation(40.f);
}

void CRectLightComponent::SetDimensions(float InWidth, float InHeight)
{
	Width = ClampRectLightSide(InWidth);
	Height = ClampRectLightSide(InHeight);
}

float CRectLightComponent::GetHalfWidth() const
{
	return ClampRectLightSide(Width) * 0.5f;
}

float CRectLightComponent::GetHalfHeight() const
{
	return ClampRectLightSide(Height) * 0.5f;
}

float CRectLightComponent::GetRollRadians()
{
	const XMVECTOR Forward = XMVector3Normalize(XMLoadFloat3(&GetForwardVector()));
	const XMVECTOR ReferenceUp = std::abs(XMVectorGetY(Forward)) < 0.99f ? XMVectorSet(0.f, 1.f, 0.f, 0.f)
		: XMVectorSet(0.f, 0.f, 1.f, 0.f);
	const XMVECTOR BaselineRight = XMVector3Normalize(XMVector3Cross(ReferenceUp, Forward));
	const XMVECTOR BaselineUp = XMVector3Cross(Forward, BaselineRight);
	const XMVECTOR Right = XMLoadFloat3(&GetRightVector());
	const float Roll = std::atan2(XMVectorGetX(XMVector3Dot(Right, BaselineUp)),
		XMVectorGetX(XMVector3Dot(Right, BaselineRight)));
	return std::isfinite(Roll) ? Roll : 0.f;
}
