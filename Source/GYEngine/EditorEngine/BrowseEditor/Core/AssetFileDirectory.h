#pragma once
#include "../../../Engine/EngineMinimal.h"
#include "Core/ImportedAsset.h"

#include <filesystem>

enum class EBrowserAssetKind { Package, Level, Wave, Prefab };

struct FBrowserAssetEntry
{
	std::string Path;
	ImportedAsset::EType Type = ImportedAsset::EType::NotImported;
	EBrowserAssetKind Kind = EBrowserAssetKind::Package;

	std::filesystem::path GetFilePath() const
	{
		return Kind == EBrowserAssetKind::Package ? std::filesystem::path(Path) : std::filesystem::u8path(Path);
	}
};

struct FFileDirectory : public std::enable_shared_from_this<FFileDirectory>
{
	// Package paths use native narrow encoding for existing package readers. Loose paths use UTF-8.
	std::vector<FBrowserAssetEntry> Assets;
	std::string FileDirectory;

	// The directory label uses UTF-8 for ImGui.
	std::string PathHead;
	std::vector<std::shared_ptr<FFileDirectory>> Directorys;

	static std::shared_ptr<FFileDirectory> Scan(const std::string& InRootPath);
	std::shared_ptr<FFileDirectory> FindDirectory(const std::string& InPath);
};
