#pragma once

#include "../../../../../Engine/EngineMinimal.h"
#include "../BlueprintSADType.h"

class FGraphicBlueprintEditor;
namespace BlueprintDeserialization
{
	//将蓝图数据反向生成到表中
	bool Deserialize(FGraphicBlueprintEditor* GraphicBlueprintEditor, const FBlueprintDatas& InDatas);

	bool Deserialize(const string& InBlueprintString, FBlueprintDatas& OutData);

	bool Deserialize(const vector<string>& BlueprintStrings, FBlueprintDatas& OutData);
}