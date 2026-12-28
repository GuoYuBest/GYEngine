#include "Pawn.h"

void GPawn::Move(float ForwardInput, float RightInput, float DeltaTime)
{
	if ((ForwardInput == 0.f && RightInput == 0.f) || DeltaTime <= 0.f)
	{
		return;
	}
	constexpr float MoveSpeedUnitsPerSecond = 10.f;
	const auto& Forward = GetForwardVector();
	const auto& Right = GetRightVector();
	const XMVECTOR Direction = XMVector3Normalize(XMVectorSet(
		Forward.x * ForwardInput + Right.x * RightInput, 0.f,
		Forward.z * ForwardInput + Right.z * RightInput, 0.f));
	XMFLOAT3 Position;
	XMStoreFloat3(&Position, XMLoadFloat3(&GetPosition()) + Direction * (MoveSpeedUnitsPerSecond * DeltaTime));
	SetPosition(Position);
}
