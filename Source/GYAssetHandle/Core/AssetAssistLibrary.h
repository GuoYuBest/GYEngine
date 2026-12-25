#pragma once
#include "AssetPackage.h"
#include "../GYAssetHandleMacro.h"

class CClassObject;
namespace AssetAssistLibrary
{
	GYASSETHANDLE_API CAssetPackage* CreateAssetPackage();
	GYASSETHANDLE_API CAssetPackage* CreateAssetPackage(const std::string& InLocalPath, const std::string& InAssetName, int ClassSelectedIndex);
	GYASSETHANDLE_API CAssetPackage* CreateAndSaveBlueprint(const std::string& InLocalPath, const std::string& InAssetName, int ClassSelectedIndex, std::string& OutError);
	GYASSETHANDLE_API CAssetPackage* LoadAssetPackage(const std::string& InLocalPath, const std::string& InAssetName);
	GYASSETHANDLE_API CAssetPackage* FindBlueprintByPath(const std::string& InAssetPath);
	GYASSETHANDLE_API bool DeleteBlueprint(const std::string& InAssetPath, std::string& OutClosedAssetName, std::string& OutError);

	GYASSETHANDLE_API void AnalysisPackageString(CAssetPackage* InPackage, const std::string& InLocalPath, const std::string& InAssetName);

	GYASSETHANDLE_API CClassObject* FindClass(const std::string& InAssetClassName);
	GYASSETHANDLE_API CCoreMinimalObject* FindObject(const std::string& InAssetClassName);
}