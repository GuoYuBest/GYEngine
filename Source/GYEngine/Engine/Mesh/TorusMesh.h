#pragma once

#include "Core/Mesh.h"
#include "TorusMesh.CodeReflection.h"

class GTorusMesh :public GMesh
{
	CODEREFLECTION()
public:
	GTorusMesh();

	virtual void Initialize();
	virtual void Tick(float DeltaTime);
	virtual void Draw(float DeltaTime);

	void CreateMesh(
		float InRadius, 
		float InSectionRadius, 
		uint32_t InAxialSubdivision,
		uint32_t InHeightSubdivision);
};