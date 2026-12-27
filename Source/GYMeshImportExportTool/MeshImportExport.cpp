#include "MeshImportExport.h"
#include "Core/FBX/FBXAssist.h"

namespace AssetImport
{
	bool LoadFbxMemory(const uint8_t* Data, size_t Size, FIERenderData& OutData, const FIEParam& Param)
	{
		return FBXAssetImport::LoadMeshData(Data, Size, OutData, Param);
	}

	void LoadMeshData(const char* InPath, EIEMeshType InType, FIERenderData& OutData, const FIEParam& InParam)
	{
		switch (InType)
		{
		case IE_FBX:
			FBXAssetImport::LoadMeshData(InPath, OutData, InParam);
			break;
		case IE_M3D:
			break;
		case IE_OBJ:
			break;
		}
	}
}

namespace AssetExport
{
	bool SaveMeshData(const char* InPath, EIEMeshType InType, const FIERenderData& InData)
	{
		return false;
	}
}
