#pragma once

#include "../Mesh/BoxMesh.h"
#include "Pawn.CodeReflection.h"

class GPawn : public GBoxMesh
{
	CODEREFLECTION()

public:
	GPawn() = default;

	bool IsAutoPossessed() const { return bAutoPossess; }
	void Move(float ForwardInput, float RightInput, float DeltaTime);

private:
	friend class CWorld;
	bool bAutoPossess = false;
};
