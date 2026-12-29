#pragma once
#include "../../TransformationComponent.h"
#include "MeshComponentType.h"
#include "../../../Mesh/Core/MeshType.h"
#include "MeshComponent.CodeReflection.h"

enum ERenderingMeshType
{
	MESH_TYPE,
	SKINNED_MESH_TYPE,
	MAX_TYPE,
};

class CMaterial;
class CMeshComponent :public CTransformationComponent
{
	CODEREFLECTION()

	CVARIABLE()
	vector<CMaterial*> Materials;
public:
	CMeshComponent();

	virtual void Initialize();

	virtual void BuildMesh(const FMeshRenderingData* InRenderingData);

	void SetMeshRenderLayerType(EMeshRenderLayerType InRenderLayerType);

	virtual ERenderingMeshType GetMeshType() const { return ERenderingMeshType::MESH_TYPE; }

	void SpawnDefaultMaterial();
public:
	void GetBoundingBox(BoundingBox& OutBoundingBox);
	BoundingBox GetBoundingBox();

public:
	UINT GetMaterialNum()const;

	EMeshRenderLayerType GetRenderLayerType()const { return MeshRenderLayerType; }

	vector<CMaterial*>* GetMaterials() { return &Materials; }

	EMeshRenderLayerType MeshRenderLayerType;

public:

	//动态反射
	bool IsDynamicReflection() const;

	void SetCastShadow(bool bNewCastShadow) { bCastShadow = bNewCastShadow; }
	bool IsCastShadow()const {return bCastShadow;}

	void SetPickup(bool bNewPickup) { bPickup = bNewPickup; }
	bool IsPickup()const { return bPickup; }

	void SetVisible(bool bNewVisible) { bVisible = bNewVisible; }
	bool IsLocallyVisible() const { return bVisible; }
	bool IsVisible() const;

protected:
	bool bCastShadow;
	bool bVisible;
	bool bPickup;
};
