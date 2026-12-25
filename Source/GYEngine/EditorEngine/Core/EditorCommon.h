#pragma once
#include "../../Engine/EngineMinimal.h"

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