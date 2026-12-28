#include "SkinnedMesh.h"
#include "Core/MeshType.h"
#include "../Mesh/Core/MeshManage.h"
#include "../Core/Construction/MacroConstruction.h"
#include "../Component/Mesh/SkinnedMeshComponent.h"

GSkinnedMesh::GSkinnedMesh()
{
	BUILD_OBJECT_PARAMETERS(, this);
	SetMeshComponent(ConstructionObject<CSkinnedMeshComponent>(Param));
}

void GSkinnedMesh::Initialize()
{
	Super::Initialize();

}

void GSkinnedMesh::Draw(float DeltaTime)
{
	Super::Draw(DeltaTime);


}

bool GSkinnedMesh::CreateMesh(const string& InPath, const FIEParam& InParam)
{
	if (!ActorMeshConstruction::CreateSkinnedMeshRenderData<CSkinnedMeshComponent>(GetMeshManage(), this, InPath, InParam))
	{
		return false;
	}
	MeshSource = {{}, InPath, InParam.bOriginalCoordinate, true};
	return true;
}
