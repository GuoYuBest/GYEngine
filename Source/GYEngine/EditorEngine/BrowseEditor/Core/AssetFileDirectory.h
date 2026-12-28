#pragma once
#include "../../../Engine/EngineMinimal.h"
#include "Core/ImportedAsset.h"

#include <filesystem>

struct FBrowserAssetEntry
{
	std::string Path;
	ImportedAsset::EType Type = ImportedAsset::EType::NotImported;
	bool bIsLevel = false;

	std::filesystem::path GetFilePath() const
	{
		return bIsLevel ? std::filesystem::u8path(Path) : std::filesystem::path(Path);
	}
};

struct FFileDirectory : public std::enable_shared_from_this<FFileDirectory>
{
	// Package paths use native narrow encoding. Level paths use UTF-8 for the path-based launcher.
	std::vector<FBrowserAssetEntry> Assets;
	std::string FileDirectory;

	// The directory label uses UTF-8 for ImGui.
	std::string PathHead;
	std::vector<std::shared_ptr<FFileDirectory>> Directorys;

	static std::shared_ptr<FFileDirectory> Scan(const std::string& InRootPath);
	std::shared_ptr<FFileDirectory> FindDirectory(const std::string& InPath);
};
