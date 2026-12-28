#pragma once

#include <DirectXMath.h>
#include <filesystem>
#include <string>

class CWorld;

struct FIndoorBakeBounds
{
	DirectX::XMFLOAT3 Min{ -6.1f, 0.f, -3.6f };
	DirectX::XMFLOAT3 Max{ 6.5f, 6.5f, 8.4f };
};

struct FIndoorBakeRecipe
{
	static bool Export(const CWorld& World, const FIndoorBakeBounds& Bounds,
		const std::filesystem::path& Path, std::string& Error);
	static bool ReadBundleBounds(const std::filesystem::path& Path, FIndoorBakeBounds& Bounds, std::string& Error);
	static bool ValidateBundle(const CWorld& World, const std::filesystem::path& Path,
		FIndoorBakeBounds& Bounds, std::string& Error);
	static bool MatchesBuiltInLayout(const CWorld& World, bool bAlternate);
	static bool PopulateBundleScene(CWorld& World, const std::filesystem::path& Path,
		FIndoorBakeBounds& Bounds, std::string& Error);
};
