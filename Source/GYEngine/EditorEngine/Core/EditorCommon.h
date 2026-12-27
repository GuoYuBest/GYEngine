#pragma once
#include "../../Engine/EngineMinimal.h"
#include "Core/ImportedAsset.h"

struct FMaterialAssetData;

bool ValidateImportedAsset(ImportedAsset::EType Type, const std::vector<uint8_t>& Payload, std::string& Error);
bool ApplyMaterialAssetToSelection(const FMaterialAssetData& Data, std::string& Error);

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
