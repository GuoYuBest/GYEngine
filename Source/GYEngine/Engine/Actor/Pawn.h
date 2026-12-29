#pragma once

#include "../Mesh/BoxMesh.h"
#include "../Component/RunnerMovementComponent.h"
#include "Pawn.CodeReflection.h"

class GPawn : public GBoxMesh
{
	CODEREFLECTION()

public:
	static constexpr DirectX::XMFLOAT3 DefaultCollisionHalfExtents{ .65f, 1.f, .65f };
	GPawn();

	bool IsAutoPossessed() const { return bAutoPossess; }
	bool Move(float ForwardInput, float RightInput, float DeltaTime);
	CRunnerMovementComponent& GetRunnerMovement() { return RunnerMovement; }
	const CRunnerMovementComponent& GetRunnerMovement() const { return RunnerMovement; }

private:
	friend class CWorld;
	bool bAutoPossess = false;
	CRunnerMovementComponent RunnerMovement;
};
