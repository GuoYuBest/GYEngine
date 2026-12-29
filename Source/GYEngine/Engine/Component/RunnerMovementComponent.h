#pragma once

#include "BoxCollisionComponent.h"
#include <vector>

class CWorld;
class GPawn;

class CRunnerMovementComponent
{
public:
	bool bEnabled = false;
	bool bUseMoveInput = false;
	float RunSpeed = 10.f;
	float JumpSpeed = 8.f;
	float Gravity = 20.f;

	bool IsGrounded() const { return bGrounded; }
	void Reset();
	void Update(const CWorld& World, GPawn& Pawn, float ForwardInput, float RightInput, bool bJumpPressed, float DeltaSeconds,
		std::vector<DirectX::XMFLOAT3>& Path);

private:
	bool Sweep(const DirectX::BoundingBox& Body, const DirectX::XMFLOAT3& Delta, FBoxSweepHit& Hit) const;
	bool HasGroundSupport(const DirectX::BoundingBox& Body) const;
	void Move(GPawn& Pawn, DirectX::XMFLOAT3 Delta, std::vector<DirectX::XMFLOAT3>& Path);

	std::vector<DirectX::BoundingBox> BlockingBoxes;
	float VerticalSpeed = 0.f;
	bool bGrounded = false;
};
