#pragma once
#include "../../Engine/EngineMinimal.h"
#include "Core/ImportedAsset.h"
#include <filesystem>

struct FMaterialAssetData;

bool ValidateImportedAsset(ImportedAsset::EType Type, const std::vector<uint8_t>& Payload, std::string& Error);
bool ApplyMaterialAssetToSelection(const FMaterialAssetData& Data,
	const std::filesystem::path& AssetPath, std::string& Error);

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
