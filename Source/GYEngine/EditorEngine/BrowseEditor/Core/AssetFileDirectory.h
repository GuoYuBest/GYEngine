#pragma once
#include "../../../Engine/EngineMinimal.h"
#include "Core/ImportedAsset.h"

struct FBrowserAssetEntry
{
	std::string Path;
	ImportedAsset::EType Type;
};

struct FFileDirectory : public std::enable_shared_from_this<FFileDirectory>
{
	// Paths use the native narrow encoding expected by the asset package APIs.
	std::vector<FBrowserAssetEntry> Assets;
	std::string FileDirectory;

	// The directory label uses UTF-8 for ImGui.
	std::string PathHead;
	std::vector<std::shared_ptr<FFileDirectory>> Directorys;

	static std::shared_ptr<FFileDirectory> Scan(const std::string& InRootPath);
	std::shared_ptr<FFileDirectory> FindDirectory(const std::string& InPath);
};
