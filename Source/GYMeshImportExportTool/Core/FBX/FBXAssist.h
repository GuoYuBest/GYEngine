#pragma once
#include "MeshImportExportToolType.h"
#include "FBXType.h"
#include <cstddef>
#include <cstdint>

//UE4 2.4
//7.5.0
namespace FBXAssetImport
{
	MESHIMPORTEXPORTTOOL_API void LoadMeshData(const char* InPath,FIERenderData& OutData, const FIEParam& InParam);
	bool LoadMeshData(const uint8_t* Data, size_t Size, FIERenderData& OutData, const FIEParam& Param);
};
