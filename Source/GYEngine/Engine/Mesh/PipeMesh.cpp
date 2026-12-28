#include "PipeMesh.h"
#include "Core/MeshType.h"
#include "../Mesh/Core/MeshManage.h"
#include "../Core/Construction/MacroConstruction.h"
#include "../Component/Mesh/PipeMeshComponent.h"

GPipeMesh::GPipeMesh()
{
	BUILD_OBJECT_PARAMETERS(, this);
	SetMeshComponent(ConstructionObject<CPipeMeshComponent>(Param));
}

void GPipeMesh::Initialize()
{

}

void GPipeMesh::Draw(float DeltaTime)
{

}

void GPipeMesh::CreateMesh(float InTopRadius, float InBottomRadius, float InHeight, float InThickness, uint32_t InAxialSubdivision, uint32_t InHeightSubdivision)
{
	if (ActorMeshConstruction::CreateMeshRenderData<CPipeMeshComponent>(GetMeshManage(), this, InTopRadius, InBottomRadius, InHeight, InThickness, InAxialSubdivision, InHeightSubdivision))
	{
		MeshSource = {{double(InTopRadius), double(InBottomRadius), double(InHeight), double(InThickness), double(InAxialSubdivision), double(InHeightSubdivision)}, {}, true, true};
	}
}
