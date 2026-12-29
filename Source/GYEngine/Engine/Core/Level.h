#pragma once

#include "CoreMacro.h"
#include <DirectXMath.h>
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

class CWorld;
class GActorObject;
struct FLevelActorRecord;

#if EDITOR_ENGINE
enum class EBoxCollisionMode;

struct FPrefabActorDescription
{
	std::string Name;
	std::string Type;
	DirectX::XMFLOAT3 Position{};
	DirectX::XMFLOAT3 Scale{};
	std::string MeshAssetPath;
	std::vector<std::string> MaterialAssetPaths;
	EBoxCollisionMode CollisionMode{};
	DirectX::XMFLOAT3 CollisionCenter{};
	DirectX::XMFLOAT3 CollisionHalfExtents{};
	std::array<DirectX::XMFLOAT3, 8> BoxGeometryCorners{};
	bool bHasBoxGeometry = false;
	bool bVisible = true;
};
#endif

enum class EPlaceableActorType
{
	Actor, StaticMesh, Pawn, Camera, Cube, Sphere, Cylinder, Cone, Plane,
	DirectionalLight, PointLight, SpotLight, RectLight, SkySphere, TriggerVolume
};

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
	float SkyLightIntensity = 1.f;
	std::string SkyTextureKey;
	std::filesystem::path IndoorBouncePath;
};

class CLevel
{
public:
	static constexpr wchar_t FileExtension[] = L".gylevel";
	static constexpr size_t MaximumActorCount = 2048;
	// Reserve the high half of the ID range for runtime-only objects.
	static constexpr std::uint64_t FirstRuntimeActorId = std::uint64_t{1} << 63;
	static std::filesystem::path GetContentDirectory();

	CLevel();
	~CLevel();
	CLevel(const CLevel&);
	CLevel& operator=(const CLevel&);
	CLevel(CLevel&&) noexcept;
	CLevel& operator=(CLevel&&) noexcept;

	CLevel Clone() const;
	bool Capture(const CWorld& World, std::string& Error);
	bool Save(const std::filesystem::path& Path, std::string& Error, bool bReplaceExisting = true) const;
	bool Load(const std::filesystem::path& Path, std::string& Error);
	bool Populate(CWorld& World, std::string& Error) const;
	bool MakeChangeSnapshot(std::string& Snapshot) const;
#if EDITOR_ENGINE
	static constexpr wchar_t PrefabExtension[] = L".gyprefab";
	static CLevel MakeProjectStarter();
	static constexpr std::array<EPlaceableActorType, 5> StaticMeshPrimitives{
		EPlaceableActorType::Cube, EPlaceableActorType::Sphere, EPlaceableActorType::Cylinder,
		EPlaceableActorType::Cone, EPlaceableActorType::Plane
	};
	static const char* GetStaticMeshPrimitiveLabel(EPlaceableActorType Type);
	static const char* GetStaticMeshPrimitiveLabel(const GActorObject& Actor);
	static bool CanReplaceStaticMesh(const GActorObject& Actor);
	static GActorObject* CreateStaticMeshPrimitive(CWorld& World, EPlaceableActorType Type, float& PlacementHeight);
	bool RemoveActor(const CWorld& World, const GActorObject& Actor, std::string& Error);
	bool RemoveActors(const CWorld& World, const std::vector<GActorObject*>& Selected, std::string& Error);
	bool RenameActor(const CWorld& World, const GActorObject& Actor, std::string_view Name, std::string& Error);
	bool DuplicateActors(const CWorld& World, const std::vector<GActorObject*>& Selected,
		const DirectX::XMFLOAT3& Offset, std::vector<std::uint64_t>& NewIds, std::string& Error);
	static bool SavePrefab(const CWorld& World, const std::vector<GActorObject*>& Selected,
		const std::filesystem::path& Path, std::string& Error);
	static bool ReadPrefabDescription(const std::filesystem::path& Path,
		std::vector<FPrefabActorDescription>& Description, std::string& Error);
	bool AppendPrefab(const CWorld& World, const std::filesystem::path& Path,
		const DirectX::XMFLOAT3& Position, std::vector<std::uint64_t>& NewIds, std::string& Error);
	bool ReplaceStaticMesh(const CWorld& World, const GActorObject& Actor, const std::filesystem::path& Path,
		size_t& ActorIndex, std::string& Error);
	bool ReplaceStaticMesh(const CWorld& World, const GActorObject& Actor, EPlaceableActorType Type,
		size_t& ActorIndex, std::string& Error);
	bool CollectGameDependencies(const std::filesystem::path& LevelPath,
		std::vector<std::filesystem::path>& Files, std::string& Error) const;
#endif

	FLevelSettings Settings;

private:
#if EDITOR_ENGINE
	bool AppendActorRecords(std::vector<FLevelActorRecord> Records, const DirectX::XMFLOAT3& Offset,
		std::vector<std::uint64_t>& NewIds, std::string& Error);
	bool ReadPrefab(const std::filesystem::path& Path, std::string& Error);
#endif
	bool Serialize(std::string& Text, std::string& Error, bool bForChangeDetection,
		std::string_view Magic = "GYLEVEL") const;
	bool ReadAsset(const std::filesystem::path& Path, std::wstring_view Extension, std::string_view AssetMagic,
		std::string& Error);
	std::uint64_t NextActorId = 1;
	std::vector<FLevelActorRecord> Actors;
};
