#include "CylinderMesh.h"
#include "Core/MeshType.h"
#include "../Mesh/Core/MeshManage.h"
#include "../Core/Construction/MacroConstruction.h"
#include "../Component/Mesh/CylinderMeshComponent.h"

GCylinderMesh::GCylinderMesh()
{
	BUILD_OBJECT_PARAMETERS(, this);
	SetMeshComponent(ConstructionObject<CCylinderMeshComponent>(Param));
}

void GCylinderMesh::Initialize()
{
	Super::Initialize();

}

void GCylinderMesh::Draw(float DeltaTime)
{
	Super::Draw(DeltaTime);


}

void GCylinderMesh::CreateMesh(float InTopRadius, float InBottomRadius, float InHeight, uint32_t InAxialSubdivision, uint32_t InHeightSubdivision)
{
	if (ActorMeshConstruction::CreateMeshRenderData<CCylinderMeshComponent>(GetMeshManage(), this, InTopRadius, InBottomRadius, InHeight, InAxialSubdivision, InHeightSubdivision))
	{
		MeshSource = {{double(InTopRadius), double(InBottomRadius), double(InHeight), double(InAxialSubdivision), double(InHeightSubdivision)}, {}, true, true};
	}
}
