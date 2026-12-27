#pragma once

#include "../GYAssetHandleMacro.h"

#include <array>
#include <filesystem>
#include <string>

struct FMaterialAssetData
{
	std::array<float, 3> BaseColor{ 0.5f, 0.5f, 0.5f };
	float Roughness = 0.5f;
	float Metallic = 0.0f;
	std::string BaseColorTexture;
	std::string NormalTexture;
};

namespace MaterialAsset
{
	GYASSETHANDLE_API bool Create(const std::filesystem::path& Directory, const std::string& Name,
		std::filesystem::path& OutPath, std::string& OutError);
	GYASSETHANDLE_API bool Load(const std::filesystem::path& Path, FMaterialAssetData& OutData, std::string& OutError);
	GYASSETHANDLE_API bool Save(const std::filesystem::path& Path, const FMaterialAssetData& Data, std::string& OutError);
}
