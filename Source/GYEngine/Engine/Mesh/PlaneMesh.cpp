#include "PlaneMesh.h"
#include "Core/MeshType.h"
#include "PlaneMesh.h"
#include "../Mesh/Core/MeshManage.h"
#include "../Core/Construction/MacroConstruction.h"
#include "../Component/Mesh/PlaneMeshComponent.h"

GPlaneMesh::GPlaneMesh()
{
	BUILD_OBJECT_PARAMETERS(, this);
	SetMeshComponent(ConstructionObject<CPlaneMeshComponent>(Param));
}

void GPlaneMesh::Initialize()
{
	Super::Initialize();


}

void GPlaneMesh::Draw(float DeltaTime)
{
	Super::Draw(DeltaTime);


}

void GPlaneMesh::CreateMesh(float InHeight, float InWidth, uint32_t InHeightSubdivide, uint32_t InWidthSubdivide)
{
	if (ActorMeshConstruction::CreateMeshRenderData<CPlaneMeshComponent>(GetMeshManage(), this, InHeight, InWidth, InHeightSubdivide, InWidthSubdivide))
	{
		MeshSource = {{double(InHeight), double(InWidth), double(InHeightSubdivide), double(InWidthSubdivide)}, {}, true, true};
	}
}

