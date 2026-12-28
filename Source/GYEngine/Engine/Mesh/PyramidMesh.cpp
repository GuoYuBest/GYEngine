#include "PyramidMesh.h"
#include "Core/MeshType.h"
#include "PlaneMesh.h"
#include "../Mesh/Core/MeshManage.h"
#include "../Core/Construction/MacroConstruction.h"
#include "../Component/Mesh/PyramidMeshComponent.h"

GPyramidMesh::GPyramidMesh()
{
	BUILD_OBJECT_PARAMETERS(, this);
	SetMeshComponent(ConstructionObject<CPyramidMeshComponent>(Param));
}

void GPyramidMesh::Initialize()
{
	Super::Initialize();


}

void GPyramidMesh::Draw(float DeltaTime)
{
	Super::Draw(DeltaTime);


}

void GPyramidMesh::CreateMesh(EPyramidNumberSides InPyramidNumberSidesType, uint32_t InHeightSubdivide, uint32_t InSize)
{
	if (ActorMeshConstruction::CreateMeshRenderData<CPyramidMeshComponent>(GetMeshManage(), this, InPyramidNumberSidesType, InHeightSubdivide, InSize))
	{
		MeshSource = {{double(InPyramidNumberSidesType), double(InHeightSubdivide), double(InSize)}, {}, true, true};
	}
}
