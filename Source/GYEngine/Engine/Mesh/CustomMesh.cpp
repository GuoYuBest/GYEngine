#include "CustomMesh.h"
#include "Core/MeshType.h"
#include "../Mesh/Core/MeshManage.h"
#include "../Core/Construction/MacroConstruction.h"
#include "../Component/Mesh/CustomMeshComponent.h"

GCustomMesh::GCustomMesh()
{
	BUILD_OBJECT_PARAMETERS(, this);
	SetMeshComponent(ConstructionObject<CCustomMeshComponent>(Param));
}

void GCustomMesh::Initialize()
{
	Super::Initialize();

}

void GCustomMesh::Draw(float DeltaTime)
{
	Super::Draw(DeltaTime);


}

bool GCustomMesh::CreateMesh(const string& InPath, const FIEParam& InParam)
{
	if (!ActorMeshConstruction::CreateMeshRenderData<CCustomMeshComponent>(GetMeshManage(), this, InPath, InParam))
	{
		return false;
	}
	MeshSource = {{}, InPath, InParam.bOriginalCoordinate, true};
	return true;
}
