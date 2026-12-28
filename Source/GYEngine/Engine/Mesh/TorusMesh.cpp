#include "TorusMesh.h"
#include "Core/MeshType.h"
#include "../Mesh/Core/MeshManage.h"
#include "TorusMesh.h"
#include "../Core/Construction/MacroConstruction.h"
#include "../Component/Mesh/TorusMeshComponent.h"

GTorusMesh::GTorusMesh()
{
	BUILD_OBJECT_PARAMETERS(, this);
	SetMeshComponent(ConstructionObject<CTorusMeshComponent>(Param));
}

void GTorusMesh::Initialize()
{

}

void GTorusMesh::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

}

void GTorusMesh::Draw(float DeltaTime)
{

}

void GTorusMesh::CreateMesh(float InRadius, float InSectionRadius, uint32_t InAxialSubdivision, uint32_t InHeightSubdivision)
{
	if (ActorMeshConstruction::CreateMeshRenderData<CTorusMeshComponent>(GetMeshManage(), this, InRadius, InSectionRadius, InAxialSubdivision, InHeightSubdivision))
	{
		MeshSource = {{double(InRadius), double(InSectionRadius), double(InAxialSubdivision), double(InHeightSubdivision)}, {}, true, true};
	}
}
