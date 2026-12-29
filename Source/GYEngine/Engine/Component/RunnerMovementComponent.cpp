#include "RunnerMovementComponent.h"
#include "../Actor/Pawn.h"
#include "../Core/World.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr float GroundProbeDistance = .002f;
	constexpr float ContactPadding = .0001f;

	bool HasTranslation(const DirectX::XMFLOAT3& Delta)
	{
		return Delta.x != 0.f || Delta.y != 0.f || Delta.z != 0.f;
	}
}

void CRunnerMovementComponent::Reset()
{
	VerticalSpeed = 0.f;
	bGrounded = false;
}

bool CRunnerMovementComponent::Sweep(const DirectX::BoundingBox& Body, const DirectX::XMFLOAT3& Delta,
	FBoxSweepHit& Hit) const
{
	bool bHit = false;
	for (const auto& Box : BlockingBoxes)
	{
		FBoxSweepHit Candidate;
		if (CBoxCollisionComponent::Sweep(Body, Delta, Box, Candidate) && (!bHit || Candidate.Time < Hit.Time))
		{
			Hit = Candidate;
			bHit = true;
		}
	}
	return bHit;
}

bool CRunnerMovementComponent::HasGroundSupport(const DirectX::BoundingBox& Body) const
{
	FBoxSweepHit Hit;
	return Sweep(Body, { 0.f, -GroundProbeDistance, 0.f }, Hit);
}

void CRunnerMovementComponent::Move(GPawn& Pawn, DirectX::XMFLOAT3 Delta, std::vector<DirectX::XMFLOAT3>& Path)
{
	const auto& Body = Pawn.GetBoxCollision();
	// Each impact removes one component of the remaining translation.
	for (int AxisCount = 0; AxisCount < 3 && HasTranslation(Delta); ++AxisCount)
	{
		FBoxSweepHit Hit;
		const bool bHit = Sweep(Body.GetBounds(Pawn), Delta, Hit);
		const float Travel = bHit ? Hit.Time : 1.f;
		auto Position = Pawn.GetPosition();
		DirectX::XMFLOAT3 Applied{ Delta.x * Travel, Delta.y * Travel, Delta.z * Travel };
		if (bHit)
		{
			float* AppliedAxes[] = { &Applied.x, &Applied.y, &Applied.z };
			float& ContactAxis = *AppliedAxes[Hit.Axis];
			ContactAxis = std::copysign((std::max)(0.f, std::abs(ContactAxis) - ContactPadding), ContactAxis);
		}
		Position.x += Applied.x;
		Position.y += Applied.y;
		Position.z += Applied.z;
		if (!std::isfinite(Position.x) || !std::isfinite(Position.y) || !std::isfinite(Position.z))
		{
			return;
		}
		Pawn.SetPosition(Position);
		Path.push_back(Body.GetBounds(Pawn).Center);
		if (!bHit)
		{
			return;
		}
		if (Hit.Axis == 1)
		{
			VerticalSpeed = 0.f;
		}
		const float Remainder = 1.f - Travel;
		Delta = { Delta.x * Remainder, Delta.y * Remainder, Delta.z * Remainder };
		float* RemainingAxes[] = { &Delta.x, &Delta.y, &Delta.z };
		*RemainingAxes[Hit.Axis] = 0.f;
	}
}

void CRunnerMovementComponent::Update(const CWorld& World, GPawn& Pawn, float ForwardInput, float RightInput, bool bJumpPressed,
	float DeltaSeconds, std::vector<DirectX::XMFLOAT3>& Path)
{
	if (!bEnabled || !std::isfinite(DeltaSeconds) || DeltaSeconds <= 0.f ||
		!std::isfinite(RunSpeed) || RunSpeed < 0.f || !std::isfinite(JumpSpeed) || JumpSpeed <= 0.f ||
		!std::isfinite(Gravity) || Gravity <= 0.f)
	{
		return;
	}
	const auto& Body = Pawn.GetBoxCollision();
	if (!CBoxCollisionComponent::HasVolume(Body.GetBounds(Pawn)))
	{
		return;
	}
	BlockingBoxes.clear();
	for (auto* Actor : World.GetActors())
	{
		if (Actor && Actor != &Pawn && Actor->IsLevelActor() && !Actor->IsPeriodOfDestruction() &&
			Actor->GetBoxCollision().Mode == EBoxCollisionMode::Block)
		{
			const auto Bounds = Actor->GetBoxCollision().GetBounds(*Actor);
			if (CBoxCollisionComponent::HasVolume(Bounds))
			{
				BlockingBoxes.push_back(Bounds);
			}
		}
	}

	const auto& Forward = Pawn.GetForwardVector();
	const auto& Right = Pawn.GetRightVector();
	if (!bUseMoveInput)
	{
		ForwardInput = 1.f;
		RightInput = 0.f;
	}
	const float DirectionX = Forward.x * ForwardInput + Right.x * RightInput;
	const float DirectionZ = Forward.z * ForwardInput + Right.z * RightInput;
	const float Length = std::hypot(DirectionX, DirectionZ);
	const bool bHasDirection = std::isfinite(Length) && Length > .0001f;
	const float Speed = RunSpeed * (std::min)(1.f, std::hypot(ForwardInput, RightInput));
	const float VelocityX = bHasDirection ? Speed * (DirectionX / Length) : 0.f;
	const float VelocityZ = bHasDirection ? Speed * (DirectionZ / Length) : 0.f;
	if (bJumpPressed && VerticalSpeed <= 0.f && HasGroundSupport(Body.GetBounds(Pawn)))
	{
		VerticalSpeed = JumpSpeed;
	}

	// Substeps approximate the vertical arc. Sweeps prevent tunneling through narrow boxes.
	constexpr float MaximumStep = 1.f / 120.f;
	constexpr float MaximumFrameTime = .25f;
	const float FrameTime = (std::min)(DeltaSeconds, MaximumFrameTime);
	const int StepCount = static_cast<int>(std::ceil(FrameTime / MaximumStep));
	const float Step = FrameTime / static_cast<float>(StepCount);
	for (int Index = 0; Index < StepCount; ++Index)
	{
		const float NextVerticalSpeed = VerticalSpeed - Gravity * Step;
		const float VerticalDelta = (VerticalSpeed * .5f + NextVerticalSpeed * .5f) * Step;
		if (!std::isfinite(NextVerticalSpeed) || !std::isfinite(VerticalDelta))
		{
			Reset();
			return;
		}
		VerticalSpeed = NextVerticalSpeed;
		Move(Pawn, { VelocityX * Step, VerticalDelta, VelocityZ * Step }, Path);
	}
	bGrounded = VerticalSpeed <= 0.f && HasGroundSupport(Body.GetBounds(Pawn));
}
