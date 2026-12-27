#pragma once
#include "Core/MeshComponent.h"
#include <string_view>
#include "CustomMeshComponent.CodeReflection.h"

//模型读取类型
enum EMeshLoadAssetType
{
	MESH_OBJ,
	MESH_FBX,
};

struct FIEParam;

class CCustomMeshComponent :public CMeshComponent
{
	CODEREFLECTION()
public:
	CCustomMeshComponent();

	void CreateMesh(FMeshRenderingData& MeshData,const string& InPath,const FIEParam& InParam);

	static bool ReadObjMesh(std::string_view Text, FMeshRenderingData& MeshData);

	void BuildKey(size_t& OutHashKey, const std::string& InPath, const FIEParam& InParam);
};
