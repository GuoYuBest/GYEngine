#pragma once
#include "../../Engine/EngineMinimal.h"
#include "Core/ImportedAsset.h"
#include <filesystem>

struct FMaterialAssetData;
class CWorld;
class GMesh;

bool ValidateImportedAsset(ImportedAsset::EType Type, const std::vector<uint8_t>& Payload, std::string& Error);
bool ValidateMaterialTextureKey(const char* Label, const std::string& Key, std::string& Error);
bool ValidateMaterialTextures(const FMaterialAssetData& Data, std::string& Error);
bool CanApplyMaterialAssetToMesh(GMesh& Mesh);
bool ApplyMaterialAssetToMesh(GMesh& Mesh, size_t SlotIndex, const FMaterialAssetData& Data,
	const std::filesystem::path& AssetPath, std::string& Error);
bool ApplyMaterialAssetToSelection(const FMaterialAssetData& Data,
	const std::filesystem::path& AssetPath, std::string& Error);
size_t RefreshMaterialAssetInWorld(CWorld& World, const FMaterialAssetData& Data,
	const std::filesystem::path& AssetPath);

enum EBlueprintSelectedType
{
	BlueprintSelected_Object,
	BlueprintSelected_Struct,
	BlueprintSelected_Enum,
	BlueprintSelected_DataTable,
};

namespace BlueprintEditorSelected
{
	void Add(EBlueprintSelectedType InType, const std::string& InBlueprintName);

	void Close(const std::string& InBlueprintName);
	void Tick(float DeltaTime);
}
