#include "Pawn.h"

#include <algorithm>
#include <cmath>

GPawn::GPawn()
{
	GetBoxCollision().HalfExtents = DefaultCollisionHalfExtents;
}

bool GPawn::Move(float ForwardInput, float RightInput, float DeltaTime)
{
	if (!std::isfinite(ForwardInput) || !std::isfinite(RightInput) || !std::isfinite(DeltaTime) ||
		std::abs(ForwardInput) > 1.f || std::abs(RightInput) > 1.f || DeltaTime <= 0.f)
	{
		return false;
	}
	if (ForwardInput == 0.f && RightInput == 0.f)
	{
		return true;
	}
	constexpr float MoveSpeedUnitsPerSecond = 10.f;
	const float InputStrength = (std::min)(1.f, std::hypot(ForwardInput, RightInput));
	const float Distance = MoveSpeedUnitsPerSecond * InputStrength * DeltaTime;
	if (!std::isfinite(Distance))
	{
		return false;
	}
	const auto& Forward = GetForwardVector();
	const auto& Right = GetRightVector();
	const XMVECTOR Direction = XMVector3Normalize(XMVectorSet(
		Forward.x * ForwardInput + Right.x * RightInput, 0.f,
		Forward.z * ForwardInput + Right.z * RightInput, 0.f));
	XMFLOAT3 Position;
	XMStoreFloat3(&Position, XMLoadFloat3(&GetPosition()) + Direction * Distance);
	if (!std::isfinite(Position.x) || !std::isfinite(Position.y) || !std::isfinite(Position.z))
	{
		return false;
	}
	SetPosition(Position);
	return true;
}
