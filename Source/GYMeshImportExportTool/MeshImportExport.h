#pragma once
#include "MeshImportExportToolType.h"
#include <cstddef>
#include <cstdint>

enum EIEMeshType
{
	IE_FBX,
	IE_M3D,
	IE_OBJ,
	IE_MAX
};

namespace AssetImport
{
	MESHIMPORTEXPORTTOOL_API void LoadMeshData(const char* InPath, EIEMeshType InType, FIERenderData& OutData, const FIEParam& InParam);
	MESHIMPORTEXPORTTOOL_API bool LoadFbxMemory(const uint8_t* Data, size_t Size,
		FIERenderData& OutData, const FIEParam& Param);
}

namespace AssetExport
{
	MESHIMPORTEXPORTTOOL_API bool SaveMeshData(const char* InPath, EIEMeshType InType, const FIERenderData& InData);
}
