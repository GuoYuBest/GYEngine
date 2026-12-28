#pragma once

#include "Core/Mesh.h"
#include "CustomMesh.CodeReflection.h"

class GCustomMesh :public GMesh
{
	CODEREFLECTION()
public:
	GCustomMesh();

	virtual void Initialize();

	virtual void Draw(float DeltaTime);

	bool CreateMesh(const string &InPath, const FIEParam& InParam = FIEParam());
};
