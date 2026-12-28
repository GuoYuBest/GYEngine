#pragma once

#include "CoreMacro.h"
#include <DirectXMath.h>
#include <filesystem>
#include <string>
#include <vector>

class CWorld;
class GActorObject;
struct FLevelActorRecord;

struct FLevelSettings
{
	DirectX::XMFLOAT3 CameraPosition{};
	DirectX::XMFLOAT3 CameraForward{0.f, 0.f, 1.f};
	DirectX::XMFLOAT3 CameraUp{0.f, 1.f, 0.f};
	bool bEnableSSAO = false;
	bool bIndoorLightingScene = false;
	bool bEnableIndoorBounce = false;
	bool bUseAlternateIndoorLayout = false;
	bool bEnableCascadedShadows = false;
	bool bEnableSoftShadows = false;
	bool bEnablePointShadowFiltering = false;
	bool bEnableVolumetricLighting = false;
	bool bEnableScreenSpaceReflections = false;
	bool bEnableScreenSpaceIndirectLighting = false;
	bool bEnableLocalReflectionProbes = false;
	std::string SkyTextureKey;
	std::filesystem::path IndoorBouncePath;
};

class CLevel
{
public:
	static constexpr wchar_t FileExtension[] = L".gylevel";
	static constexpr size_t MaximumActorCount = 2048;
	static std::filesystem::path GetContentDirectory();

	CLevel();
	~CLevel();
	CLevel(CLevel&&) noexcept;
	CLevel& operator=(CLevel&&) noexcept;

	bool Capture(const CWorld& World, std::string& Error);
	bool Save(const std::filesystem::path& Path, std::string& Error, bool bReplaceExisting = true) const;
	bool Load(const std::filesystem::path& Path, std::string& Error);
	bool Populate(CWorld& World, std::string& Error) const;
	bool MakeChangeSnapshot(std::string& Snapshot) const;
#if EDITOR_ENGINE
	static CLevel MakeProjectStarter();
	bool RemoveActor(const CWorld& World, const GActorObject& Actor, std::string& Error);
	bool ReplaceStaticMesh(const CWorld& World, const GActorObject& Actor, const std::filesystem::path& Path,
		size_t& ActorIndex, std::string& Error);
	bool CollectGameDependencies(const std::filesystem::path& LevelPath,
		std::vector<std::filesystem::path>& Files, std::string& Error) const;
#endif

	FLevelSettings Settings;

private:
	bool Serialize(std::string& Text, std::string& Error, bool bForChangeDetection) const;
	std::vector<FLevelActorRecord> Actors;
};
