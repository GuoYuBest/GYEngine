#pragma once

#include "Core/Mesh.h"
#include "SkinnedMesh.CodeReflection.h"

class GSkinnedMesh :public GMesh
{
	CODEREFLECTION()
public:
	GSkinnedMesh();

	virtual void Initialize();

	virtual void Draw(float DeltaTime);

	bool CreateMesh(const string &InPath, const FIEParam& InParam = FIEParam());
};
