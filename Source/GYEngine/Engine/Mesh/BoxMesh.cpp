#include "BoxMesh.h"
#include "Core/MeshType.h"
#include "../Mesh/Core/MeshManage.h"
#include "../Core/Construction/MacroConstruction.h"
#include "../Component/Mesh/BoxMeshComponent.h"

GBoxMesh::GBoxMesh()
{
	BUILD_OBJECT_PARAMETERS(, this);
	SetMeshComponent(ConstructionObject<CBoxMeshComponent>(Param));
}

void GBoxMesh::Initialize()
{
	Super::Initialize();


}

void GBoxMesh::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

}

void GBoxMesh::Draw(float DeltaTime)
{
	Super::Draw(DeltaTime);


}

void GBoxMesh::CreateMesh(float InHeight, float InWidth, float InDepth)
{
	if (ActorMeshConstruction::CreateMeshRenderData<CBoxMeshComponent>(GetMeshManage(), this, InHeight, InWidth, InDepth))
	{
		MeshSource = {{double(InHeight), double(InWidth), double(InDepth)}, {}, true, true};
	}
}
