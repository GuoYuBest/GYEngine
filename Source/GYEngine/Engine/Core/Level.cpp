#include "Level.h"
#include "Camera.h"
#include "World.h"
#include "../Actor/CameraActor.h"
#include "../Actor/Pawn.h"
#include "../Actor/TriggerVolume.h"
#include "Core/ImportedAsset.h"
#include "Core/Path/EnginePath.h"
#include "../Actor/Light/ParallelLight.h"
#include "../Actor/Light/PointLight.h"
#include "../Actor/Light/RectLight.h"
#include "../Actor/Light/SpotLight.h"
#include "../Actor/Sky/Fog.h"
#include "../Actor/Sky/Sky.h"
#include "../Component/Light/RectLightComponent.h"
#include "../Component/Light/SpotLightComponent.h"
#include "../Component/Mesh/Core/MeshComponent.h"
#include "../Component/Sky/FogComponent.h"
#include "../Config/EngineRenderConfig.h"
#include "../Mesh/BoxMesh.h"
#include "../Mesh/ConeMesh.h"
#include "../Mesh/CustomMesh.h"
#include "../Mesh/CylinderMesh.h"
#include "../Mesh/PipeMesh.h"
#include "../Mesh/PlaneMesh.h"
#include "../Mesh/PyramidMesh.h"
#include "../Mesh/SkinnedMesh.h"
#include "../Mesh/SphereMesh.h"
#include "../Mesh/TorusMesh.h"
#include "../Mesh/Core/Material/Material.h"
#if EDITOR_ENGINE
#include "../Rendering/DirectX12/DDSTextureLoader.h"
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <set>
#include <sstream>
#include <string_view>
#include <typeindex>

namespace
{
	namespace fs = std::filesystem;
	constexpr size_t MaxLevelBytes = 16 * 1024 * 1024;
	constexpr size_t MaxMaterials = 256;
	constexpr size_t MaxText = 1024;
	constexpr unsigned LegacyLevelVersion = 1;
	constexpr unsigned SkyLightLevelVersion = 2;
	constexpr unsigned GameplayLevelVersion = 3;
	constexpr unsigned IdentifiedLevelVersion = 4;

	enum class ELevelActorType
	{
		Box, Plane, Sphere, Cylinder, Cone, Pyramid, Torus, Pipe, StaticMesh, SkinnedMesh, Sky,
		DirectionalLight, PointLight, SpotLight, RectLight, Fog, Actor, Pawn, Camera, TriggerVolume, Unsupported
	};
	constexpr std::array<std::string_view, static_cast<size_t>(ELevelActorType::Unsupported)> ActorTypes{
		"box", "plane", "sphere", "cylinder", "cone", "pyramid", "torus", "pipe", "static-mesh", "skinned-mesh", "sky",
		"directional-light", "point-light", "spot-light", "rect-light", "fog", "actor", "pawn", "camera", "trigger-volume"
	};

#if EDITOR_ENGINE
	struct FStaticMeshPrimitivePreset
	{
		EPlaceableActorType PlaceableType;
		ELevelActorType LevelType;
		const char* Label;
		std::array<double, 6> Parameters;
		float PlacementHeight;
	};

	constexpr FStaticMeshPrimitivePreset StaticMeshPrimitivePresets[] = {
		{ EPlaceableActorType::Cube, ELevelActorType::Box, "Cube", { 2., 2., 2. }, 1.f },
		{ EPlaceableActorType::Sphere, ELevelActorType::Sphere, "Sphere", { 1., 32., 32. }, 1.f },
		{ EPlaceableActorType::Cylinder, ELevelActorType::Cylinder, "Cylinder", { 1., 1., 2., 32., 1. }, 1.f },
		{ EPlaceableActorType::Cone, ELevelActorType::Cone, "Cone", { 1., 2., 32., 1. }, 1.f },
		{ EPlaceableActorType::Plane, ELevelActorType::Plane, "Plane", { 2., 2., 2., 2. }, .01f }
	};

	const FStaticMeshPrimitivePreset* FindStaticMeshPrimitive(EPlaceableActorType Type)
	{
		for (const auto& Preset : StaticMeshPrimitivePresets)
		{
			if (Preset.PlaceableType == Type)
			{
				return &Preset;
			}
		}
		return nullptr;
	}

	const FStaticMeshPrimitivePreset* FindStaticMeshPrimitive(ELevelActorType Type)
	{
		for (const auto& Preset : StaticMeshPrimitivePresets)
		{
			if (Preset.LevelType == Type)
			{
				return &Preset;
			}
		}
		return nullptr;
	}

	bool IsReplaceableStaticMesh(ELevelActorType Type)
	{
		return Type == ELevelActorType::StaticMesh || FindStaticMeshPrimitive(Type);
	}
#endif

	struct FLevelTransform
	{
		XMFLOAT3 Position{};
		XMFLOAT3 Scale{1.f, 1.f, 1.f};
		XMFLOAT3 Right{1.f, 0.f, 0.f};
		XMFLOAT3 Up{0.f, 1.f, 0.f};
		XMFLOAT3 Forward{0.f, 0.f, 1.f};
	};

	struct FLevelMaterial
	{
		int Type = 0;
		int Display = 0;
		bool bDynamicReflection = false;
		fvector_4d BaseColor;
		fvector_3d Specular;
		fvector_3d Fresnel;
		float Roughness = 0.f;
		float Metallicity = 0.f;
		float Transparency = 0.f;
		float Refraction = 0.f;
		std::array<float, 3> Params{};
		XMFLOAT4X4 Transform{};
		std::string BaseTexture;
		std::string NormalTexture;
		std::string SpecularTexture;
		std::string AssetPath;
	};
}

struct FLevelActorRecord
{
	ELevelActorType Type = ELevelActorType::Unsupported;
	std::string Name;
	std::uint64_t ActorId = 0;
	FLevelTransform Root;
	FLevelTransform Component;
	FLevelTransform LightMesh;
	FMeshSource Mesh;
	std::vector<FLevelMaterial> Materials;
	int Layer = 0;
	bool bVisible = true;
	bool bActorVisible = true;
	bool bCastShadow = true;
	bool bPickup = true;
	bool bAnimatePosition = false;
	bool bLightMesh = false;
	bool bStartup = false;
	float FieldOfViewDegrees = 45.f;
	bool bCameraFollow = false;
	XMFLOAT3 CameraFollowOffset{0.f, 4.f, -8.f};
	float CameraFollowSmoothing = 8.f;
	int CollisionMode = static_cast<int>(EBoxCollisionMode::Disabled);
	XMFLOAT3 CollisionHalfExtents{1.f, 1.f, 1.f};
	XMFLOAT3 CollisionOffset{};
	bool bRunnerEnabled = false;
	bool bUseMoveInput = false;
	float RunSpeed = CRunnerMovementComponent{}.RunSpeed;
	float JumpSpeed = CRunnerMovementComponent{}.JumpSpeed;
	float Gravity = CRunnerMovementComponent{}.Gravity;
#if EDITOR_ENGINE
	bool bReplacingStaticMesh = false;
#endif
	fvector_3d Intensity;
	float Start = 0.f;
	float End = 0.f;
	float InnerAngle = 0.f;
	float OuterAngle = 0.f;
	float Width = 0.f;
	float Height = 0.f;
	float PointPhase = 0.f;
	std::array<float, 3> AuthoredPointPositionX{};
	fvector_color FogColor;
	float FogStart = 0.f;
	float FogRange = 0.f;
	float FogHeight = 0.f;
	float FogTransparency = 0.f;
};

namespace
{
	template<class... T>
	bool ValidNumbers(T... Values)
	{
		return (... && (std::isfinite(Values) && std::abs(Values) <= 1.e8));
	}

	bool ValidVector(const XMFLOAT3& Value)
	{
		return ValidNumbers(Value.x, Value.y, Value.z);
	}

	bool ValidText(std::string_view Text)
	{
		return Text.size() <= MaxText && std::none_of(Text.begin(), Text.end(), [](unsigned char Character)
		{
			return Character < 32 || Character == 127;
		});
	}

	bool IsRelativeProjectPath(const fs::path& Path)
	{
		return !Path.empty() && !Path.has_root_path() && std::none_of(Path.begin(), Path.end(), [](const fs::path& Part)
		{
			return Part == L".." || Part == L"." || Part.empty() || Part.native().find(L':') != std::wstring::npos;
		});
	}

	bool DecodePath(const std::string& Text, fs::path& Path)
	{
		try
		{
			Path = fs::u8path(Text);
			return Text.empty() || IsRelativeProjectPath(Path);
		}
		catch (const std::exception&)
		{
			return false;
		}
	}

	bool GetContentPath(const fs::path& Source, fs::path& Absolute, fs::path& Relative)
	{
		std::error_code Error;
		const auto Root = fs::canonical(FEnginePathHelper::GetEngineContentPath(), Error);
		if (Error)
		{
			return false;
		}
		Absolute = fs::canonical(Root / Source, Error);
		Relative = Absolute.lexically_relative(Root);
		return !Error && IsRelativeProjectPath(Relative) && fs::is_regular_file(Absolute, Error) && !Error;
	}

	bool ResolveMeshAsset(const FLevelActorRecord& Actor, std::string& Resolved)
	{
		fs::path Source, Absolute, Relative;
		if (!DecodePath(Actor.Mesh.AssetPath, Source) || !GetContentPath(Source, Absolute, Relative))
		{
			return false;
		}
		const auto Extension = Absolute.extension().native();
		const bool bSkinned = Actor.Type == ELevelActorType::SkinnedMesh;
		const bool bFbx = _wcsicmp(Extension.c_str(), L".fbx") == 0;
		const bool bObj = _wcsicmp(Extension.c_str(), L".obj") == 0;
		const auto Type = _wcsicmp(Extension.c_str(), L".gy") == 0
			? ImportedAsset::GetType(Absolute) : ImportedAsset::EType::NotImported;
		if (!(bFbx || Type == ImportedAsset::EType::Fbx || (!bSkinned && (bObj || Type == ImportedAsset::EType::Obj))))
		{
			return false;
		}
		try
		{
			Resolved = Absolute.string();
			return true;
		}
		catch (const std::exception&)
		{
			return false;
		}
	}

	bool IsAvailableMaterialAsset(const std::string& AssetPath)
	{
		if (AssetPath.empty())
		{
			return true;
		}
		fs::path Source, Absolute, Relative;
		return DecodePath(AssetPath, Source) && GetContentPath(Source, Absolute, Relative) &&
			ImportedAsset::GetType(Absolute) == ImportedAsset::EType::Material;
	}

#if EDITOR_ENGINE
	class FLevelDependencyCollector
	{
	public:
		FLevelDependencyCollector(fs::path InRoot, std::string& InError)
			: Root(std::move(InRoot)), Content(Root / L"Content"), Error(InError) {}

		bool AddFile(const fs::path& Relative, bool bOptional = false)
		{
			if (!IsRelativeProjectPath(Relative) || !ValidText(Relative.generic_u8string()))
			{
				Error = "Invalid project dependency path: " + Relative.generic_u8string();
				return false;
			}
			std::error_code FileError;
			const auto Path = Root / Relative;
			if (!fs::exists(Path, FileError) && !FileError && bOptional)
			{
				return true;
			}
			const auto Absolute = fs::canonical(Path, FileError);
			const auto CanonicalRelative = Absolute.lexically_relative(Root);
			if (FileError || !IsRelativeProjectPath(CanonicalRelative) ||
				!fs::is_regular_file(Absolute, FileError) || FileError)
			{
				Error = "Missing or invalid project dependency: " + Relative.generic_u8string();
				return false;
			}
			for (auto Part = Path; Part != Root; Part = Part.parent_path())
			{
				if (GetFileAttributesW(Part.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT)
				{
					Error = "Project dependency uses a symbolic link or junction: " + Relative.generic_u8string();
					return false;
				}
			}
			Files.insert(CanonicalRelative);
			return true;
		}

		bool IndexRawTextures()
		{
			std::error_code FileError;
			for (fs::recursive_directory_iterator Entry(Content, fs::directory_options::skip_permission_denied, FileError), End;
				!FileError && Entry != End; Entry.increment(FileError))
			{
				const auto& Path = Entry->path();
				const DWORD Attributes = GetFileAttributesW(Path.c_str());
				if (Attributes == INVALID_FILE_ATTRIBUTES || (Attributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
					(Path.parent_path() == Content && _wcsicmp(Path.filename().c_str(), L"Lighting") == 0))
				{
					Entry.disable_recursion_pending();
					continue;
				}
				if (!(Attributes & FILE_ATTRIBUTE_DIRECTORY) && _wcsicmp(Path.extension().c_str(), L".dds") == 0)
				{
					RawTextures.push_back(Path.lexically_relative(Root));
				}
			}
			if (FileError)
			{
				Error = "Could not enumerate Content to resolve Level textures.";
				return false;
			}
			return true;
		}

		bool AddTexture(const std::string& Key, bool bCube, bool bOptional = false)
		{
			if (Key.empty())
			{
				return true;
			}
			// The runtime resolves imported DDS packages by Content path and loose DDS by case-sensitive stem.
			fs::path Reference(Key);
			const bool bImported = _wcsicmp(Reference.extension().c_str(), L".gy") == 0;
			if (bImported && Key.front() == '/')
			{
				// Imported texture keys are also serialized in their canonical /content-relative form.
				Reference = fs::path(Key.substr(1));
			}
			if (!IsRelativeProjectPath(Reference))
			{
				Error = "Texture key must be portable inside Content: " + Key;
				return false;
			}
			if (bImported)
			{
				fs::path Absolute, ContentRelative;
				std::vector<uint8_t> Payload;
				bool bIsCube = false;
				if (!GetContentPath(Reference, Absolute, ContentRelative) ||
					!ImportedAsset::Read(Absolute, ImportedAsset::EType::Dds, Payload) ||
					!DirectX::ValidateDDSTextureData(Payload.data(), Payload.size(), bIsCube) || bIsCube != bCube ||
					_wcsicmp(ContentRelative.begin()->c_str(), L"Lighting") == 0)
				{
					Error = "Missing or invalid imported texture for key: " + Key;
					return false;
				}
				return AddFile(fs::path(L"Content") / Reference);
			}
			fs::path Match;
			for (const auto& File : RawTextures)
			{
				const auto Stem = File.stem().native();
				constexpr std::wstring_view CubeSuffix = L"_cubemap";
				const bool bIsCube = Stem.size() >= CubeSuffix.size() &&
					_wcsicmp(Stem.c_str() + Stem.size() - CubeSuffix.size(), CubeSuffix.data()) == 0;
				if (bIsCube == bCube && File.stem() == Reference)
				{
					if (!Match.empty())
					{
						Error = "Ambiguous loose DDS texture stem: " + Key + ". Use a Content-relative imported texture key.";
						return false;
					}
					Match = File;
				}
			}
			if (Match.empty())
			{
				if (bCube && Key == "x1_CubeMap")
				{
					const auto Builtin = fs::path(FEnginePathHelper::GetEngineBuiltinContentPath()) / L"Texture/x1_CubeMap.dds";
					const DWORD Attributes = GetFileAttributesW(Builtin.c_str());
					if (Attributes != INVALID_FILE_ATTRIBUTES &&
						!(Attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
					{
						// PackageWindows.ps1 resolves this exact built-in dependency from the engine repository.
						Files.emplace(L"@EngineDefault:x1_CubeMap");
						return true;
					}
				}
				if (!bOptional)
				{
					Error = "Missing texture for Level key: " + Key;
				}
				return bOptional;
			}
			return AddFile(Match);
		}

		bool AddLighting(const FLevelSettings& Settings, const std::set<std::string>& SkyKeys)
		{
			const fs::path Lighting = L"Content/Lighting";
			if (!AddEnvironment(Lighting))
			{
				return false;
			}
			std::error_code DirectoryError;
			for (fs::directory_iterator Entry(Root / Lighting / L"Skies", DirectoryError), End;
				!DirectoryError && Entry != End; Entry.increment(DirectoryError))
			{
				const auto Profile = Entry->path().lexically_relative(Root);
				const auto Manifest = Profile / L"sky-key.txt";
				std::ifstream Input(Root / Manifest);
				char Key[512]{};
				if (Input.getline(Key, sizeof(Key)) && SkyKeys.count(Key) &&
					(!AddFile(Manifest) || !AddEnvironment(Profile)))
				{
					return false;
				}
			}
			if (Settings.bEnableLocalReflectionProbes)
			{
				for (const auto* Index : { L"0", L"1" })
				{
					const auto Probe = Lighting / L"Probes" / Index;
					const auto Manifest = Probe / L"probe.txt";
					std::ifstream Input(Root / Manifest);
					float X, Y, Z, Radius;
					if ((Input >> X >> Y >> Z >> Radius) && std::isfinite(X) && std::isfinite(Y) && std::isfinite(Z) &&
						std::isfinite(Radius) && Radius > 0.f &&
						(!AddFile(Manifest) || !AddFile(Probe / L"SkySpecular_CubeMap.dds", true)))
					{
						return false;
					}
				}
			}
			if (!Settings.IndoorBouncePath.empty())
			{
				auto Recipe = Settings.IndoorBouncePath;
				Recipe.replace_extension(L".inl");
				return AddFile(Settings.IndoorBouncePath) && AddFile(Recipe, true);
			}
			return !Settings.bIndoorLightingScene || !Settings.bEnableIndoorBounce ||
				AddFile(Lighting / (Settings.bUseAlternateIndoorLayout ? L"IndoorAlternateBounce.dds" : L"IndoorCornerBounce.dds"));
		}

		const fs::path Root;
		std::set<fs::path> Files;

	private:
		bool AddEnvironment(const fs::path& Directory)
		{
			return AddFile(Directory / L"SkyIrradiance_CubeMap.dds", true) &&
				AddFile(Directory / L"SkySpecular_CubeMap.dds", true) &&
				AddFile(Directory / L"EnvironmentBRDF.dds", true);
		}

		const fs::path Content;
		std::string& Error;
		std::vector<fs::path> RawTextures;
	};
#endif

	bool ValidSettings(const FLevelSettings& Settings)
	{
		if (!ValidVector(Settings.CameraPosition) || !ValidVector(Settings.CameraForward) || !ValidVector(Settings.CameraUp) ||
			!ValidText(Settings.SkyTextureKey) || !ValidText(Settings.IndoorBouncePath.generic_u8string()))
		{
			return false;
		}
		const auto Forward = XMLoadFloat3(&Settings.CameraForward);
		const auto Up = XMLoadFloat3(&Settings.CameraUp);
		return XMVectorGetX(XMVector3LengthSq(XMVector3Cross(Forward, Up))) > 1.e-6f &&
			Settings.SkyLightIntensity >= 0.f && Settings.SkyLightIntensity <= FEngineRenderConfig::MaximumSkyLightIntensity &&
			(Settings.IndoorBouncePath.empty() || (IsRelativeProjectPath(Settings.IndoorBouncePath) &&
				Settings.IndoorBouncePath.extension() == L".dds"));
	}

	bool IsMesh(ELevelActorType Type)
	{
		return Type <= ELevelActorType::Sky || Type == ELevelActorType::Pawn;
	}

	bool IsLight(ELevelActorType Type)
	{
		return Type >= ELevelActorType::DirectionalLight && Type <= ELevelActorType::RectLight;
	}

	bool IsAssetMesh(ELevelActorType Type)
	{
		return Type == ELevelActorType::StaticMesh || Type == ELevelActorType::SkinnedMesh;
	}

	bool ValidMeshGeometry(const FLevelActorRecord& Actor)
	{
		const auto& P = Actor.Mesh.Parameters;
		const auto Size = [](double Value) { return Value >= .0001 && Value <= 100000.; };
		const auto Radius = [&](double Value) { return Value == 0. || Size(Value); };
		const auto Count = [](double Value, unsigned Minimum) { return Value >= Minimum && Value <= 128. && Value == std::floor(Value); };
		if (!Actor.Mesh.bInitialized || !ValidText(Actor.Mesh.AssetPath) ||
			!std::all_of(P.begin(), P.end(), [](double Value) { return ValidNumbers(Value); }))
		{
			return false;
		}
		switch (Actor.Type)
		{
		case ELevelActorType::Box:
		case ELevelActorType::Pawn:
			return Size(P[0]) && Size(P[1]) && Size(P[2]);
		case ELevelActorType::Plane:
			return Size(P[0]) && Size(P[1]) && Count(P[2], 2) && Count(P[3], 2);
		case ELevelActorType::Sphere:
			// Retain the subdivision limits used by existing Level records.
			return Size(P[0]) && Count(P[1], 3) && Count(P[2], 2) && P[2] <= P[1] &&
				(P[3] == 0. || P[3] == 1.);
		case ELevelActorType::Sky:
			return P[0] == 2. && P[1] == 100. && P[2] == 100. && P[3] == 1.;
		case ELevelActorType::Cylinder:
			return Radius(P[0]) && Radius(P[1]) && P[0] + P[1] > 0. && Size(P[2]) && Count(P[3], 3) && Count(P[4], 1);
		case ELevelActorType::Cone:
		case ELevelActorType::Torus:
			return Size(P[0]) && Size(P[1]) && Count(P[2], 3) && Count(P[3], 1);
		case ELevelActorType::Pyramid:
			return P[0] <= 5. && Count(P[0], 3) && Count(P[1], 1) && P[2] >= 1. && P[2] <= 100000. && P[2] == std::floor(P[2]);
		case ELevelActorType::Pipe:
			return Size(P[0]) && Size(P[1]) && Size(P[2]) && Size(P[3]) && P[3] < (std::min)(P[0], P[1]) &&
				Count(P[4], 3) && Count(P[5], 1) && (P[4] + 1.) * (P[5] + 3.) * 4. <= 65535.;
		case ELevelActorType::StaticMesh:
		case ELevelActorType::SkinnedMesh:
		{
			fs::path Path;
			return !Actor.Mesh.AssetPath.empty() && DecodePath(Actor.Mesh.AssetPath, Path);
		}
		default:
			return false;
		}
	}

	bool ValidTransform(const FLevelTransform& Transform)
	{
		if (!ValidVector(Transform.Position) || !ValidVector(Transform.Scale) || !ValidVector(Transform.Right) ||
			!ValidVector(Transform.Up) || !ValidVector(Transform.Forward))
		{
			return false;
		}
		const auto Right = XMLoadFloat3(&Transform.Right);
		const auto Up = XMLoadFloat3(&Transform.Up);
		const auto Forward = XMLoadFloat3(&Transform.Forward);
		return std::abs(XMVectorGetX(XMVector3LengthSq(Right)) - 1.f) < .05f &&
			std::abs(XMVectorGetX(XMVector3LengthSq(Up)) - 1.f) < .05f &&
			std::abs(XMVectorGetX(XMVector3LengthSq(Forward)) - 1.f) < .05f &&
			XMVectorGetX(XMVector3Dot(XMVector3Cross(Right, Up), Forward)) > .95f;
	}

	bool ValidMaterial(const FLevelMaterial& M)
	{
		const bool bMaterialType = (M.Type >= 0 && M.Type <= 15) || M.Type == PBR || M.Type == SubsurfaceSkin ||
			M.Type == Fresnel || M.Type == ShadowTexture;
		fs::path SourcePath;
		if (!bMaterialType || (M.Display != PointDisplay && M.Display != WireframeDisplay && M.Display != TriangleDisplay) ||
			!ValidText(M.BaseTexture) || !ValidText(M.NormalTexture) || !ValidText(M.SpecularTexture) ||
			!ValidText(M.AssetPath) || !DecodePath(M.AssetPath, SourcePath) ||
			(!SourcePath.empty() && _wcsicmp(SourcePath.extension().c_str(), L".gy") != 0) ||
			!ValidNumbers(M.BaseColor.x, M.BaseColor.y, M.BaseColor.z, M.BaseColor.w, M.Specular.x, M.Specular.y, M.Specular.z,
				M.Fresnel.x, M.Fresnel.y, M.Fresnel.z, M.Roughness, M.Metallicity, M.Transparency, M.Refraction,
				M.Params[0], M.Params[1], M.Params[2]))
		{
			return false;
		}
		for (const auto& Row : M.Transform.m)
		{
			if (!ValidNumbers(Row[0], Row[1], Row[2], Row[3]))
			{
				return false;
			}
		}
		return true;
	}

	bool ValidActor(const FLevelActorRecord& Actor)
	{
		if (Actor.Type == ELevelActorType::Unsupported || Actor.Name.empty() || !ValidText(Actor.Name) ||
			!ValidTransform(Actor.Root) ||
			Actor.CollisionMode < static_cast<int>(EBoxCollisionMode::Disabled) ||
			Actor.CollisionMode > static_cast<int>(EBoxCollisionMode::Overlap) ||
			!ValidVector(Actor.CollisionHalfExtents) || !ValidVector(Actor.CollisionOffset) ||
			Actor.CollisionHalfExtents.x <= 0.f || Actor.CollisionHalfExtents.y <= 0.f || Actor.CollisionHalfExtents.z <= 0.f ||
			!ValidNumbers(Actor.RunSpeed, Actor.JumpSpeed, Actor.Gravity) ||
			Actor.RunSpeed < 0.f || Actor.JumpSpeed <= 0.f || Actor.Gravity <= 0.f)
		{
			return false;
		}
		if (Actor.Type == ELevelActorType::TriggerVolume)
		{
			return Actor.CollisionMode == static_cast<int>(EBoxCollisionMode::Overlap);
		}
		if (Actor.CollisionMode == static_cast<int>(EBoxCollisionMode::Overlap))
		{
			return false;
		}
		if (IsMesh(Actor.Type))
		{
			const bool bLayer = Actor.Type == ELevelActorType::Sky ? Actor.Layer == RENDERLAYER_BACKGROUND :
				Actor.Type == ELevelActorType::SkinnedMesh ? Actor.Layer == RENDERLAYER_SKINNED_OPAQUE :
				Actor.Layer == RENDERLAYER_OPAQUE || Actor.Layer == RENDERLAYER_TRANSPARENT ||
				Actor.Layer == RENDERLAYER_OPAQUE_REFLECTOR;
			return bLayer && ValidTransform(Actor.Component) && ValidMeshGeometry(Actor) &&
				!Actor.Materials.empty() && Actor.Materials.size() <= MaxMaterials &&
				std::all_of(Actor.Materials.begin(), Actor.Materials.end(), ValidMaterial);
		}
		if (IsLight(Actor.Type))
		{
			return ValidTransform(Actor.Component) && (!Actor.bLightMesh || ValidTransform(Actor.LightMesh)) &&
				ValidNumbers(Actor.Intensity.x, Actor.Intensity.y, Actor.Intensity.z, Actor.Start, Actor.End,
					Actor.InnerAngle, Actor.OuterAngle, Actor.Width, Actor.Height, Actor.PointPhase) &&
				(Actor.Type != ELevelActorType::SpotLight || Actor.InnerAngle <= Actor.OuterAngle) &&
				(Actor.Type != ELevelActorType::RectLight || (Actor.Width >= .01f && Actor.Width <= 1000.f &&
					Actor.Height >= .01f && Actor.Height <= 1000.f));
		}
		if (Actor.Type == ELevelActorType::Actor)
		{
			return true;
		}
		if (Actor.Type == ELevelActorType::Camera)
		{
			return Actor.FieldOfViewDegrees >= GCameraActor::MinimumFieldOfViewDegrees &&
				Actor.FieldOfViewDegrees <= GCameraActor::MaximumFieldOfViewDegrees &&
				ValidVector(Actor.CameraFollowOffset) && std::isfinite(Actor.CameraFollowSmoothing) &&
				Actor.CameraFollowSmoothing >= 0.f && Actor.CameraFollowSmoothing <= FGameplayCameraFollowSettings::MaximumSmoothing;
		}
		return ValidNumbers(Actor.FogColor.r, Actor.FogColor.g, Actor.FogColor.b, Actor.FogColor.a,
			Actor.FogStart, Actor.FogRange, Actor.FogHeight, Actor.FogTransparency);
	}

	struct FLevelWriter
	{
		std::ostream& Stream;

		template<class... T>
		bool Fields(const T&... Values) { return (... && Write(Values)); }

		template<class T>
		bool Write(const T& Value) { return bool(Stream << ' ' << Value); }

		bool Write(const std::string& Value) { return bool(Stream << ' ' << std::quoted(Value)); }
		bool Write(const fs::path& Value) { return Write(Value.generic_u8string()); }
		bool Write(const XMFLOAT3& V) { return Fields(V.x, V.y, V.z); }
	};

	struct FLevelReader
	{
		std::istream& Stream;

		template<class... T>
		bool Fields(T&... Values) { return (... && Read(Values)); }

		template<class T>
		bool Read(T& Value) { return bool(Stream >> Value); }

		bool Read(std::string& Value)
		{
			Stream >> std::ws;
			return Stream.peek() == '"' && bool(Stream >> std::quoted(Value)) && ValidText(Value);
		}
		bool Read(fs::path& Value)
		{
			std::string Text;
			return Read(Text) && DecodePath(Text, Value);
		}
		bool Read(XMFLOAT3& V) { return Fields(V.x, V.y, V.z); }
	};

	template<class FArchive, class FSettings>
	bool ExchangeSettings(FArchive& File, FSettings& S, unsigned Version)
	{
		return File.Fields(S.CameraPosition, S.CameraForward, S.CameraUp, S.bEnableSSAO, S.bIndoorLightingScene,
			S.bEnableIndoorBounce, S.bUseAlternateIndoorLayout, S.bEnableCascadedShadows, S.bEnableSoftShadows,
			S.bEnablePointShadowFiltering, S.bEnableVolumetricLighting, S.bEnableScreenSpaceReflections,
			S.bEnableScreenSpaceIndirectLighting, S.bEnableLocalReflectionProbes, S.SkyTextureKey, S.IndoorBouncePath) &&
			(Version == LegacyLevelVersion || File.Fields(S.SkyLightIntensity));
	}

	template<class FArchive, class FTransform>
	bool ExchangeTransform(FArchive& File, FTransform& T)
	{
		return File.Fields(T.Position, T.Scale, T.Right, T.Up, T.Forward);
	}

	template<class FArchive, class FMaterial>
	bool ExchangeMaterial(FArchive& File, FMaterial& M)
	{
		if (!File.Fields(M.Type, M.Display, M.bDynamicReflection, M.BaseColor.x, M.BaseColor.y, M.BaseColor.z, M.BaseColor.w,
			M.Specular.x, M.Specular.y, M.Specular.z, M.Fresnel.x, M.Fresnel.y, M.Fresnel.z,
			M.Roughness, M.Metallicity, M.Transparency, M.Refraction, M.Params[0], M.Params[1], M.Params[2],
			M.BaseTexture, M.NormalTexture, M.SpecularTexture, M.AssetPath))
		{
			return false;
		}
		for (auto& Row : M.Transform.m)
		{
			if (!File.Fields(Row[0], Row[1], Row[2], Row[3]))
			{
				return false;
			}
		}
		return true;
	}

	template<class FArchive, class FActor>
	bool ExchangeActor(FArchive& File, FActor& A)
	{
		if (!File.Fields(A.Name) || !ExchangeTransform(File, A.Root))
		{
			return false;
		}
		if (IsMesh(A.Type))
		{
			return ExchangeTransform(File, A.Component) && File.Fields(A.Layer, A.bVisible, A.bCastShadow, A.bPickup,
				A.Mesh.AssetPath, A.Mesh.bOriginalCoordinate, A.Mesh.Parameters[0], A.Mesh.Parameters[1], A.Mesh.Parameters[2],
				A.Mesh.Parameters[3], A.Mesh.Parameters[4], A.Mesh.Parameters[5]) &&
				(A.Type != ELevelActorType::Pawn || File.Fields(A.bStartup));
		}
		if (IsLight(A.Type))
		{
			return ExchangeTransform(File, A.Component) && File.Fields(A.Intensity.x, A.Intensity.y, A.Intensity.z,
				A.Start, A.End, A.InnerAngle, A.OuterAngle, A.Width, A.Height, A.bAnimatePosition, A.PointPhase, A.bLightMesh) &&
				(!A.bLightMesh || ExchangeTransform(File, A.LightMesh));
		}
		if (A.Type == ELevelActorType::Actor || A.Type == ELevelActorType::TriggerVolume)
		{
			return true;
		}
		if (A.Type == ELevelActorType::Camera)
		{
			return File.Fields(A.bStartup, A.FieldOfViewDegrees);
		}
		return File.Fields(A.FogColor.r, A.FogColor.g, A.FogColor.b, A.FogColor.a,
			A.FogStart, A.FogRange, A.FogHeight, A.FogTransparency);
	}

	template<class FArchive, class FActor>
	bool ExchangeGameplay(FArchive& File, FActor& A)
	{
		return File.Fields(A.CollisionMode, A.CollisionHalfExtents, A.CollisionOffset) &&
			(A.Type != ELevelActorType::Pawn || File.Fields(A.bRunnerEnabled, A.RunSpeed, A.JumpSpeed, A.Gravity));
	}

	template<class FArchive, class FActor>
	bool ExchangeIdentifiedActor(FArchive& File, FActor& A)
	{
		return File.Fields(A.ActorId, A.bActorVisible) &&
			(A.Type != ELevelActorType::Pawn || File.Fields(A.bUseMoveInput)) &&
			(A.Type != ELevelActorType::Camera ||
				File.Fields(A.bCameraFollow, A.CameraFollowOffset, A.CameraFollowSmoothing));
	}

	bool ReadActor(FLevelReader& File, FLevelActorRecord& Actor, unsigned Version)
	{
		std::string Kind;
		if (!(File.Stream >> Kind))
		{
			return false;
		}
		const auto Found = std::find(ActorTypes.begin(), ActorTypes.end(), Kind);
		if (Found == ActorTypes.end())
		{
			return false;
		}
		Actor.Type = static_cast<ELevelActorType>(Found - ActorTypes.begin());
		if (Version < GameplayLevelVersion && Actor.Type == ELevelActorType::Pawn)
		{
			Actor.CollisionHalfExtents = GPawn::DefaultCollisionHalfExtents;
		}
		if ((Actor.Type == ELevelActorType::TriggerVolume && Version < GameplayLevelVersion) ||
			!ExchangeActor(File, Actor) || (Version >= GameplayLevelVersion && !ExchangeGameplay(File, Actor)) ||
			(Version >= IdentifiedLevelVersion && !ExchangeIdentifiedActor(File, Actor)))
		{
			return false;
		}
		if (IsMesh(Actor.Type))
		{
			size_t Count = 0;
			if (!File.Fields(Count) || Count == 0 || Count > MaxMaterials)
			{
				return false;
			}
			Actor.Mesh.bInitialized = true;
			Actor.Materials.resize(Count);
			for (auto& Material : Actor.Materials)
			{
				if (!ExchangeMaterial(File, Material))
				{
					return false;
				}
			}
		}
		return ValidActor(Actor);
	}

	bool WriteAtomic(const fs::path& Path, const std::string& Text, std::string& Error, bool bReplaceExisting)
	{
		static std::atomic_uint NextFile{0};
		const fs::path Temporary(Path.native() + L".tmp-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
			std::to_wstring(NextFile.fetch_add(1, std::memory_order_relaxed)));
		const HANDLE Output = CreateFileW(Temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (Output == INVALID_HANDLE_VALUE)
		{
			Error = "Could not create the temporary Level file (Windows error " + std::to_string(GetLastError()) + ").";
			return false;
		}
		DWORD Written = 0;
		const bool bWritten = WriteFile(Output, Text.data(), static_cast<DWORD>(Text.size()), &Written, nullptr) &&
			Written == Text.size() && FlushFileBuffers(Output);
		CloseHandle(Output);
		const DWORD MoveFlags = MOVEFILE_WRITE_THROUGH | (bReplaceExisting ? MOVEFILE_REPLACE_EXISTING : 0);
		if (!bWritten || !MoveFileExW(Temporary.c_str(), Path.c_str(), MoveFlags))
		{
			DeleteFileW(Temporary.c_str());
			Error = "Could not write the Level file. Check the directory and file permissions.";
			return false;
		}
		return true;
	}

	FLevelTransform CaptureTransform(CTransformationComponent& Component)
	{
		const auto Scale = Component.GetScale();
		return {Component.GetPosition(), XMFLOAT3(Scale.x, Scale.y, Scale.z),
			Component.GetRightVector(), Component.GetUPVector(), Component.GetForwardVector()};
	}

	void ApplyTransform(CTransformationComponent& Component, const FLevelTransform& T)
	{
		Component.SetPosition(T.Position);
		Component.SetScale(fvector_3d(T.Scale.x, T.Scale.y, T.Scale.z));
		Component.SetRotationBasis(T.Right, T.Up, T.Forward);
	}

	FLevelMaterial CaptureMaterial(CMaterial& Material)
	{
		return {Material.GetMaterialType(), Material.GetMaterialDisplayStatus(), Material.IsDynamicReflection() != 0.f,
			Material.GetBaseColor(), Material.GetSpecularColor(), Material.GetFresnelF0(), Material.GetRoughness(),
			Material.GetMetallicity().x, Material.GetTransparency(), Material.GetRefractiveValue(),
			{Material.GetFloatParam(0), Material.GetFloatParam(1), Material.GetFloatParam(2)}, Material.GetMaterialTransform(),
			Material.GetBaseColorIndexKey(), Material.GetNormalIndexKey(), Material.GetSpecularKey(), Material.GetSourceAssetPath()};
	}

	void ApplyMaterial(CMaterial& Material, const FLevelMaterial& M)
	{
		Material.SetMaterialType(static_cast<EMaterialType>(M.Type));
		Material.SetMaterialDisplayStatus(static_cast<EMaterialDisplayStatusType>(M.Display));
		Material.SetDynamicReflection(M.bDynamicReflection);
		Material.SetBaseColor(M.BaseColor);
		Material.SetSpecular(M.Specular);
		Material.SetFresnelF0(M.Fresnel);
		Material.SetRoughness(M.Roughness);
		Material.SetMetallicity(M.Metallicity);
		Material.SetTransparency(M.Transparency);
		Material.SetRefractiveValue(M.Refraction);
		for (int Index = 0; Index < static_cast<int>(M.Params.size()); ++Index)
		{
			Material.SetFloatParam(Index, M.Params[Index]);
		}
		Material.GetMaterialTransform() = M.Transform;
		Material.SetBaseColor(M.BaseTexture);
		Material.SetNormal(M.NormalTexture);
		Material.SetSpecular(M.SpecularTexture);
		Material.SetSourceAssetPath(M.AssetPath);
	}

	ELevelActorType GetActorType(const GActorObject& Actor)
	{
		static const std::array<std::type_index, ActorTypes.size()> NativeTypes{
			typeid(GBoxMesh), typeid(GPlaneMesh), typeid(GSphereMesh), typeid(GCylinderMesh), typeid(GConeMesh),
			typeid(GPyramidMesh), typeid(GTorusMesh), typeid(GPipeMesh), typeid(GCustomMesh), typeid(GSkinnedMesh),
			typeid(GSky), typeid(GParallelLight), typeid(GPointLight), typeid(GSpotLight), typeid(GRectLight), typeid(GFog),
			typeid(GActorObject), typeid(GPawn), typeid(GCameraActor), typeid(GTriggerVolume)
		};
		return static_cast<ELevelActorType>(std::find(NativeTypes.begin(), NativeTypes.end(), std::type_index(typeid(Actor))) -
			NativeTypes.begin());
	}

	bool CaptureMesh(GMesh& Mesh, FLevelActorRecord& Actor, std::string& Error)
	{
		Actor.Mesh = Mesh.GetMeshSource();
		if (Actor.Type == ELevelActorType::Pawn)
		{
			Actor.bStartup = static_cast<GPawn&>(Mesh).IsAutoPossessed();
		}
		if (!Actor.Mesh.bInitialized)
		{
			Error = "Mesh has no saved source geometry: " + Actor.Name;
			return false;
		}
		if (IsAssetMesh(Actor.Type))
		{
			fs::path Absolute, Relative;
			if (!GetContentPath(fs::path(Actor.Mesh.AssetPath), Absolute, Relative))
			{
				Error = "Mesh source must exist under Content: " + Actor.Name;
				return false;
			}
			Actor.Mesh.AssetPath = Relative.generic_u8string();
			std::string Resolved;
			if (!ResolveMeshAsset(Actor, Resolved))
			{
				Error = "Invalid Content mesh for actor " + Actor.Name + ": " + Actor.Mesh.AssetPath;
				return false;
			}
		}
		const auto* Materials = Mesh.GetMaterials();
		if (Materials->empty() || Materials->size() > MaxMaterials)
		{
			Error = "Mesh must have between 1 and 256 material slots: " + Actor.Name;
			return false;
		}
		auto& Component = *Mesh.GetMeshComponent();
		Actor.Component = CaptureTransform(Component);
		Actor.Layer = Component.GetRenderLayerType();
		Actor.bVisible = Component.IsLocallyVisible();
		Actor.bCastShadow = Component.IsCastShadow();
		Actor.bPickup = Component.IsPickup();
		for (auto* Material : *Materials)
		{
			if (!Material)
			{
				Error = "Mesh contains an empty material slot: " + Actor.Name;
				return false;
			}
			if (!IsAvailableMaterialAsset(Material->GetSourceAssetPath()))
			{
				Error = "Missing or invalid Content material for actor " + Actor.Name + ": " + Material->GetSourceAssetPath();
				return false;
			}
			Actor.Materials.push_back(CaptureMaterial(*Material));
		}
		return true;
	}

	void CaptureLight(GLight& Light, FLevelActorRecord& Actor)
	{
		auto& Component = *const_cast<CLightComponent*>(Light.GetLightComponent());
		Actor.Component = CaptureTransform(Component);
		Actor.Intensity = Component.GetLightIntensity();
		if (auto* Glyph = Component.GetLightMesh())
		{
			Actor.bLightMesh = true;
			Actor.LightMesh = CaptureTransform(*Glyph);
		}
		if (const auto* Range = dynamic_cast<const GRangeLight*>(&Light))
		{
			Actor.Start = Range->GetStartAttenuation();
			Actor.End = Range->GetEndAttenuation();
		}
		if (const auto* Point = dynamic_cast<const GPointLight*>(&Light))
		{
			Actor.bAnimatePosition = Point->IsPositionAnimated();
			Actor.PointPhase = Point->time;
			Actor.AuthoredPointPositionX = { Point->GetAuthoredPositionX(Actor.Root.Position.x),
				Point->GetAuthoredPositionX(Actor.Component.Position.x), Point->GetAuthoredPositionX(Actor.LightMesh.Position.x) };
		}
		if (const auto* Spot = dynamic_cast<const CSpotLightComponent*>(&Component))
		{
			Actor.InnerAngle = Spot->GetConicalInnerCorner();
			Actor.OuterAngle = Spot->GetConicalOuterCorner();
		}
		if (const auto* Rect = dynamic_cast<const CRectLightComponent*>(&Component))
		{
			Actor.Width = 2.f * Rect->GetHalfWidth();
			Actor.Height = 2.f * Rect->GetHalfHeight();
		}
	}

	void CaptureFog(const GFog& Fog, FLevelActorRecord& Actor)
	{
		const auto& Component = *Fog.GetFogComponent();
		Actor.FogColor = Component.GetFogColor();
		Actor.FogStart = Component.GetFogStart();
		Actor.FogRange = Component.GetFogRange();
		Actor.FogHeight = Component.GetFogHeight();
		Actor.FogTransparency = Component.GetFogTransparentCoefficient();
	}

	bool ShouldSkip(const GActorObject& Actor)
	{
		return !Actor.IsLevelActor() || Actor.IsRuntimeActor() || dynamic_cast<const GCamera*>(&Actor) ||
			Actor.IsPeriodOfDestruction();
	}

#if EDITOR_ENGINE
	bool FindLevelActorIndex(const CWorld& World, const GActorObject& Actor, size_t& ActorIndex)
	{
		const auto& WorldActors = World.GetActors();
		const auto Found = std::find(WorldActors.begin(), WorldActors.end(), &Actor);
		if (Found == WorldActors.end() || ShouldSkip(**Found))
		{
			return false;
		}
		ActorIndex = static_cast<size_t>(std::count_if(WorldActors.begin(), Found, [](GActorObject* Object)
			{ return Object && !ShouldSkip(*Object); }));
		return true;
	}

	bool GetSelectedActorIndices(const CWorld& World, const std::vector<GActorObject*>& Selected,
		std::vector<size_t>& Indices, std::string& Error)
	{
		Indices.clear();
		std::set<size_t> Unique;
		for (const auto* Actor : Selected)
		{
			size_t Index = 0;
			if (!Actor || !FindLevelActorIndex(World, *Actor, Index) || !Unique.insert(Index).second)
			{
				Error = "Select distinct Level actors from the current world.";
				return false;
			}
			Indices.push_back(Index);
		}
		if (Indices.empty())
		{
			Error = "Select at least one Level actor.";
			return false;
		}
		return true;
	}

	bool IsProjectPrefabPath(const fs::path& Path, bool bExisting)
	{
		if (_wcsicmp(Path.extension().c_str(), CLevel::PrefabExtension) != 0)
		{
			return false;
		}
		if (bExisting)
		{
			fs::path Absolute;
			fs::path Relative;
			return GetContentPath(Path, Absolute, Relative) &&
				_wcsicmp(Absolute.extension().c_str(), CLevel::PrefabExtension) == 0;
		}
		std::error_code Error;
		const auto Content = fs::canonical(FEnginePathHelper::GetEngineContentPath(), Error);
		if (Error)
		{
			return false;
		}
		const auto Absolute = fs::weakly_canonical(Path, Error);
		if (Error)
		{
			return false;
		}
		const auto Relative = Absolute.lexically_relative(Content);
		return IsRelativeProjectPath(Relative) && fs::is_directory(Absolute.parent_path(), Error) && !Error;
	}

	void TranslateActorRecord(FLevelActorRecord& Actor, const XMFLOAT3& Offset)
	{
		const auto Translate = [&Offset](FLevelTransform& Transform)
		{
			Transform.Position.x += Offset.x;
			Transform.Position.y += Offset.y;
			Transform.Position.z += Offset.z;
		};
		Translate(Actor.Root);
		if (IsMesh(Actor.Type) || IsLight(Actor.Type))
		{
			Translate(Actor.Component);
		}
		if (Actor.bLightMesh)
		{
			Translate(Actor.LightMesh);
		}
		for (auto& AuthoredX : Actor.AuthoredPointPositionX)
		{
			AuthoredX += Offset.x;
		}
	}
#endif

	GMesh* CreateLevelMeshGeometry(CWorld& World, const FLevelActorRecord& A, const std::string& ResolvedPath)
	{
		const auto& P = A.Mesh.Parameters;
		const auto MakePlacedMesh = [&](auto* Type) -> auto*
		{
			using TMesh = std::remove_pointer_t<decltype(Type)>;
			auto* Mesh = World.CreateActorObject<TMesh>();
			Mesh->SetMeshRenderLayerType(static_cast<EMeshRenderLayerType>(A.Layer));
			return Mesh;
		};
		GMesh* Mesh = nullptr;
		FIEParam Import;
		Import.bOriginalCoordinate = A.Mesh.bOriginalCoordinate;
		switch (A.Type)
		{
		case ELevelActorType::Box:
		{
			auto* Box = MakePlacedMesh(static_cast<GBoxMesh*>(nullptr));
			Box->CreateMesh(float(P[0]), float(P[1]), float(P[2]));
			Mesh = Box;
			break;
		}
		case ELevelActorType::Pawn:
		{
			auto* Pawn = MakePlacedMesh(static_cast<GPawn*>(nullptr));
			Pawn->CreateMesh(float(P[0]), float(P[1]), float(P[2]));
			if (A.bStartup)
			{
				World.SetStartupActor(Pawn, true);
			}
			Mesh = Pawn;
			break;
		}
		case ELevelActorType::Plane:
		{
			auto* Plane = MakePlacedMesh(static_cast<GPlaneMesh*>(nullptr));
			Plane->CreateMesh(float(P[0]), float(P[1]), uint32_t(P[2]), uint32_t(P[3]));
			Mesh = Plane;
			break;
		}
		case ELevelActorType::Sphere:
		{
			auto* Sphere = MakePlacedMesh(static_cast<GSphereMesh*>(nullptr));
			Sphere->CreateMesh(float(P[0]), uint32_t(P[1]), uint32_t(P[2]), P[3] != 0.);
			Mesh = Sphere;
			break;
		}
		case ELevelActorType::Sky:
			Mesh = World.CreateActorObject<GSky>();
			break;
		case ELevelActorType::Cylinder:
		{
			auto* Cylinder = MakePlacedMesh(static_cast<GCylinderMesh*>(nullptr));
			Cylinder->CreateMesh(float(P[0]), float(P[1]), float(P[2]), uint32_t(P[3]), uint32_t(P[4]));
			Mesh = Cylinder;
			break;
		}
		case ELevelActorType::Cone:
		{
			auto* Cone = MakePlacedMesh(static_cast<GConeMesh*>(nullptr));
			Cone->CreateMesh(float(P[0]), float(P[1]), uint32_t(P[2]), uint32_t(P[3]));
			Mesh = Cone;
			break;
		}
		case ELevelActorType::Pyramid:
		{
			auto* Pyramid = MakePlacedMesh(static_cast<GPyramidMesh*>(nullptr));
			Pyramid->CreateMesh(static_cast<EPyramidNumberSides>(uint32_t(P[0])), uint32_t(P[1]), uint32_t(P[2]));
			Mesh = Pyramid;
			break;
		}
		case ELevelActorType::Torus:
		{
			auto* Torus = MakePlacedMesh(static_cast<GTorusMesh*>(nullptr));
			Torus->CreateMesh(float(P[0]), float(P[1]), uint32_t(P[2]), uint32_t(P[3]));
			Mesh = Torus;
			break;
		}
		case ELevelActorType::Pipe:
		{
			auto* Pipe = MakePlacedMesh(static_cast<GPipeMesh*>(nullptr));
			Pipe->CreateMesh(float(P[0]), float(P[1]), float(P[2]), float(P[3]), uint32_t(P[4]), uint32_t(P[5]));
			Mesh = Pipe;
			break;
		}
		case ELevelActorType::StaticMesh:
		{
			auto* Static = MakePlacedMesh(static_cast<GCustomMesh*>(nullptr));
			Mesh = Static->CreateMesh(ResolvedPath, Import) ? Static : nullptr;
			break;
		}
		case ELevelActorType::SkinnedMesh:
		{
			auto* Skinned = MakePlacedMesh(static_cast<GSkinnedMesh*>(nullptr));
			Mesh = Skinned->CreateMesh(ResolvedPath, Import) ? Skinned : nullptr;
			break;
		}
		default:
			return nullptr;
		}
		return Mesh && Mesh->GetMeshSource().bInitialized ? Mesh : nullptr;
	}

	GMesh* PopulateMesh(CWorld& World, const FLevelActorRecord& A, const std::string& ResolvedPath)
	{
		auto* Mesh = CreateLevelMeshGeometry(World, A, ResolvedPath);
		if (!Mesh)
		{
			return nullptr;
		}
		const bool bCompatibleMaterialSlots = Mesh->GetMaterialNum() == A.Materials.size();
		if (!bCompatibleMaterialSlots
#if EDITOR_ENGINE
			&& !A.bReplacingStaticMesh
#endif
		)
		{
			return nullptr;
		}
		ApplyTransform(*Mesh->GetRootComponent(), A.Root);
		auto& Component = *Mesh->GetMeshComponent();
		ApplyTransform(Component, A.Component);
		Component.SetVisible(A.bVisible);
		Component.SetCastShadow(A.bCastShadow);
		Component.SetPickup(A.bPickup);
		if (bCompatibleMaterialSlots)
		{
			for (size_t Index = 0; Index < A.Materials.size(); ++Index)
			{
				ApplyMaterial(*(*Mesh->GetMaterials())[Index], A.Materials[Index]);
			}
		}
		return Mesh;
	}

	GLight* PopulateLight(CWorld& World, const FLevelActorRecord& A)
	{
		GLight* Light = nullptr;
		switch (A.Type)
		{
		case ELevelActorType::DirectionalLight:
			Light = World.CreateActorObject<GParallelLight>();
			break;
		case ELevelActorType::PointLight:
		{
			auto* Point = World.CreateActorObject<GPointLight>();
			Point->SetAnimatePosition(A.bAnimatePosition);
			Point->time = A.PointPhase;
			Light = Point;
			break;
		}
		case ELevelActorType::SpotLight:
		{
			auto* Spot = World.CreateActorObject<GSpotLight>();
			Spot->SetConicalInnerCorner(A.InnerAngle);
			Spot->SetConicalOuterCorner(A.OuterAngle);
			Light = Spot;
			break;
		}
		case ELevelActorType::RectLight:
		{
			auto* Rect = World.CreateActorObject<GRectLight>();
			Rect->SetDimensions(A.Width, A.Height);
			Light = Rect;
			break;
		}
		default:
			return nullptr;
		}
		if (auto* Range = dynamic_cast<GRangeLight*>(Light))
		{
			Range->SetStartAttenuation(A.Start);
			Range->SetEndAttenuation(A.End);
		}
		ApplyTransform(*Light->GetRootComponent(), A.Root);
		auto& Component = *const_cast<CLightComponent*>(Light->GetLightComponent());
		ApplyTransform(Component, A.Component);
		if (A.bLightMesh && Component.GetLightMesh())
		{
			ApplyTransform(*Component.GetLightMesh(), A.LightMesh);
		}
		Light->SetLightIntensity(A.Intensity);
		return Light;
	}

	GFog* PopulateFog(CWorld& World, const FLevelActorRecord& A)
	{
		auto* Fog = World.CreateActorObject<GFog>();
		ApplyTransform(*Fog->GetRootComponent(), A.Root);
		Fog->SetFogColor(A.FogColor);
		Fog->SetFogStart(A.FogStart);
		Fog->SetFogRange(A.FogRange);
		Fog->SetFogHeight(A.FogHeight);
		Fog->SetFogTransparentCoefficient(A.FogTransparency);
		return Fog;
	}
}

CLevel::CLevel() = default;
CLevel::~CLevel() = default;
CLevel::CLevel(const CLevel&) = default;
CLevel& CLevel::operator=(const CLevel&) = default;
CLevel::CLevel(CLevel&&) noexcept = default;
CLevel& CLevel::operator=(CLevel&&) noexcept = default;

CLevel CLevel::Clone() const
{
	return *this;
}

std::filesystem::path CLevel::GetContentDirectory()
{
	return std::filesystem::path(FEnginePathHelper::GetEngineContentPath()) / L"Levels";
}

#if EDITOR_ENGINE
CLevel CLevel::MakeProjectStarter()
{
	CLevel Level;
	Level.Settings.CameraPosition = {0.f, 8.f, -18.f};
	constexpr float ForwardY = -0.4061385f;
	constexpr float ForwardZ = 0.9138115f;
	Level.Settings.CameraForward = {0.f, ForwardY, ForwardZ};
	Level.Settings.CameraUp = {0.f, ForwardZ, -ForwardY};

	FLevelActorRecord Ground;
	Ground.Type = ELevelActorType::Plane;
	Ground.Name = "Level Ground";
	Ground.Layer = RENDERLAYER_OPAQUE;
	Ground.Mesh = {{30., 30., 2., 2., 0., 0.}, {}, true, true};
	FLevelMaterial Surface;
	Surface.Type = EMaterialType::Lambert;
	Surface.Display = TriangleDisplay;
	Surface.BaseColor = fvector_4d(0.45f, 0.45f, 0.45f, 1.f);
	Surface.Specular = fvector_3d(0.f);
	Surface.Fresnel = fvector_3d(0.f);
	Surface.Roughness = 0.7f;
	XMStoreFloat4x4(&Surface.Transform, XMMatrixIdentity());
	Ground.Materials.push_back(std::move(Surface));
	Level.Actors.push_back(std::move(Ground));

	FLevelActorRecord Light;
	Light.Type = ELevelActorType::DirectionalLight;
	Light.Name = "Directional Light";
	Light.Root.Position = {0.f, 12.f, -8.f};
	const auto Basis = XMMatrixRotationRollPitchYaw(XM_PIDIV4, XMConvertToRadians(-35.f), 0.f);
	XMStoreFloat3(&Light.Root.Right, Basis.r[0]);
	XMStoreFloat3(&Light.Root.Up, Basis.r[1]);
	XMStoreFloat3(&Light.Root.Forward, Basis.r[2]);
	Light.Component = Light.Root;
	Light.Intensity = fvector_3d(1.5f);
	Level.Actors.push_back(std::move(Light));

	FLevelActorRecord Sky;
	Sky.Type = ELevelActorType::Sky;
	Sky.Name = "Sky Sphere";
	Sky.Root.Scale = {4000.f, 4000.f, 4000.f};
	Sky.Component = Sky.Root;
	Sky.Layer = RENDERLAYER_BACKGROUND;
	Sky.Mesh = {{2., 100., 100., 1.}, {}, true, true};
	FLevelMaterial SkyMaterial;
	SkyMaterial.Type = EMaterialType::BaseColor;
	SkyMaterial.Display = TriangleDisplay;
	SkyMaterial.BaseColor = fvector_4d(0.f, 0.f, 0.f, 1.f);
	SkyMaterial.Specular = fvector_3d(1.f);
	SkyMaterial.Fresnel = fvector_3d(0.f);
	SkyMaterial.Roughness = 0.2f;
	SkyMaterial.Transparency = 1.f;
	SkyMaterial.Refraction = 1.1f;
	SkyMaterial.BaseTexture = "x1_CubeMap";
	XMStoreFloat4x4(&SkyMaterial.Transform, XMMatrixIdentity());
	Sky.Materials.push_back(std::move(SkyMaterial));
	Level.Actors.push_back(std::move(Sky));
	for (auto& Actor : Level.Actors)
	{
		Actor.ActorId = Level.NextActorId++;
	}
	return Level;
}

bool CLevel::RemoveActor(const CWorld& World, const GActorObject& Actor, std::string& Error)
{
	size_t ActorIndex;
	if (!FindLevelActorIndex(World, Actor, ActorIndex) || ActorIndex >= Actors.size())
	{
		Error = "Choose an actor in the current Level to delete.";
		return false;
	}
	Actors.erase(Actors.begin() + ActorIndex);
	return true;
}

bool CLevel::RemoveActors(const CWorld& World, const std::vector<GActorObject*>& Selected, std::string& Error)
{
	std::vector<size_t> Indices;
	if (!GetSelectedActorIndices(World, Selected, Indices, Error) || !Capture(World, Error))
	{
		return false;
	}
	std::sort(Indices.rbegin(), Indices.rend());
	for (const auto Index : Indices)
	{
		Actors.erase(Actors.begin() + Index);
	}
	return true;
}

bool CLevel::RenameActor(const CWorld& World, const GActorObject& Actor, std::string_view Name, std::string& Error)
{
	size_t Index = 0;
	if (!FindLevelActorIndex(World, Actor, Index) || !ValidText(Name) || Name.find_first_not_of(' ') == Name.npos)
	{
		Error = "Choose a Level actor and enter a valid name.";
		return false;
	}
	if (!Capture(World, Error))
	{
		return false;
	}
	if (std::any_of(Actors.begin(), Actors.end(), [Name, ActorId = Actor.GetActorId()](const auto& Other)
		{ return Other.ActorId != ActorId && Other.Name == Name; }))
	{
		Error = "An actor in this Level already uses that name.";
		return false;
	}
	Actors[Index].Name = Name;
	return true;
}

bool CLevel::AppendActorRecords(std::vector<FLevelActorRecord> Records, const XMFLOAT3& Offset,
	std::vector<std::uint64_t>& NewIds, std::string& Error)
{
	NewIds.clear();
	if (Records.empty() || Records.size() > MaximumActorCount - Actors.size() ||
		Records.size() > FirstRuntimeActorId - NextActorId || !ValidVector(Offset))
	{
		Error = "The new actors exceed the Level limits or have an invalid position.";
		return false;
	}
	std::set<std::string> Names;
	for (const auto& Actor : Actors)
	{
		Names.insert(Actor.Name);
	}
	for (auto& Actor : Records)
	{
		const std::string BaseName = Actor.Name.size() <= MaxText - 16 ? Actor.Name : "Actor";
		for (size_t Suffix = 2; !Names.insert(Actor.Name).second; ++Suffix)
		{
			Actor.Name = BaseName + " " + std::to_string(Suffix);
		}
		Actor.bStartup = false;
		TranslateActorRecord(Actor, Offset);
		if (!ValidActor(Actor))
		{
			Error = "Could not place actor at the requested position: " + Actor.Name;
			return false;
		}
	}
	Actors.reserve(Actors.size() + Records.size());
	NewIds.reserve(Records.size());
	for (auto& Actor : Records)
	{
		Actor.ActorId = NextActorId++;
		NewIds.push_back(Actor.ActorId);
		Actors.push_back(std::move(Actor));
	}
	return true;
}

bool CLevel::DuplicateActors(const CWorld& World, const std::vector<GActorObject*>& Selected, const XMFLOAT3& Offset,
	std::vector<std::uint64_t>& NewIds, std::string& Error)
{
	std::vector<size_t> Indices;
	NewIds.clear();
	if (!GetSelectedActorIndices(World, Selected, Indices, Error) || !Capture(World, Error))
	{
		return false;
	}
	std::vector<FLevelActorRecord> Copies;
	Copies.reserve(Indices.size());
	for (const auto Index : Indices)
	{
		Copies.push_back(Actors[Index]);
	}
	return AppendActorRecords(std::move(Copies), Offset, NewIds, Error);
}

bool CLevel::SavePrefab(const CWorld& World, const std::vector<GActorObject*>& Selected, const fs::path& Path,
	std::string& Error)
{
	if (!IsProjectPrefabPath(Path, false))
	{
		Error = "Choose a new .gyprefab file inside the project's Content folder.";
		return false;
	}
	CLevel Snapshot;
	std::vector<size_t> Indices;
	if (!GetSelectedActorIndices(World, Selected, Indices, Error) || !Snapshot.Capture(World, Error))
	{
		return false;
	}
	CLevel Prefab;
	const auto Origin = Snapshot.Actors[Indices.front()].Root.Position;
	for (const auto Index : Indices)
	{
		auto Actor = std::move(Snapshot.Actors[Index]);
		Actor.ActorId = Prefab.NextActorId++;
		Actor.bStartup = false;
		TranslateActorRecord(Actor, {-Origin.x, -Origin.y, -Origin.z});
		if (!ValidActor(Actor))
		{
			Error = "A prefab actor is outside the valid local position range: " + Actor.Name;
			return false;
		}
		Prefab.Actors.push_back(std::move(Actor));
	}
	std::string Text;
	return Prefab.Serialize(Text, Error, false, "GYPREFAB") && WriteAtomic(Path, Text, Error, false);
}

bool CLevel::ReadPrefab(const fs::path& Path, std::string& Error)
{
	if (!IsProjectPrefabPath(Path, true))
	{
		Error = "Choose a .gyprefab file in the project's Content folder.";
		return false;
	}
	return ReadAsset(Path, PrefabExtension, "GYPREFAB", Error);
}

bool CLevel::ReadPrefabDescription(const fs::path& Path, std::vector<FPrefabActorDescription>& Description,
	std::string& Error)
{
	CLevel Prefab;
	if (!Prefab.ReadPrefab(Path, Error))
	{
		return false;
	}
	std::vector<FPrefabActorDescription> Actors;
	Actors.reserve(Prefab.Actors.size());
	for (const auto& Record : Prefab.Actors)
	{
		auto& Actor = Actors.emplace_back();
		Actor.Name = Record.Name;
		Actor.Type = ActorTypes[static_cast<size_t>(Record.Type)];
		Actor.Position = Record.Root.Position;
		Actor.Scale = Record.Root.Scale;
		Actor.bVisible = Record.bActorVisible && (!IsMesh(Record.Type) || Record.bVisible);
		Actor.MeshAssetPath = Record.Mesh.AssetPath;
		for (const auto& Material : Record.Materials)
		{
			Actor.MaterialAssetPaths.push_back(Material.AssetPath);
		}
		Actor.CollisionMode = static_cast<EBoxCollisionMode>(Record.CollisionMode);
		if (Actor.CollisionMode != EBoxCollisionMode::Disabled)
		{
			const auto& Offset = Record.CollisionOffset;
			const auto& Extents = Record.CollisionHalfExtents;
			Actor.CollisionCenter = {
				Actor.Position.x + Offset.x * Actor.Scale.x,
				Actor.Position.y + Offset.y * Actor.Scale.y,
				Actor.Position.z + Offset.z * Actor.Scale.z
			};
			Actor.CollisionHalfExtents = {
				Extents.x * std::abs(Actor.Scale.x),
				Extents.y * std::abs(Actor.Scale.y),
				Extents.z * std::abs(Actor.Scale.z)
			};
		}
		if (Record.Type == ELevelActorType::Box || Record.Type == ELevelActorType::Pawn)
		{
			Actor.bHasBoxGeometry = true;
			const auto& Transform = Record.Component;
			const auto& Size = Record.Mesh.Parameters; // Box geometry stores height, width, depth.
			const float HalfWidth = static_cast<float>(Size[1]) * Transform.Scale.x * .5f;
			const float HalfHeight = static_cast<float>(Size[0]) * Transform.Scale.y * .5f;
			const float HalfDepth = static_cast<float>(Size[2]) * Transform.Scale.z * .5f;
			const auto Origin = XMLoadFloat3(&Transform.Position);
			const auto Right = XMLoadFloat3(&Transform.Right) * HalfWidth;
			const auto Up = XMLoadFloat3(&Transform.Up) * HalfHeight;
			const auto Forward = XMLoadFloat3(&Transform.Forward) * HalfDepth;
			for (size_t Index = 0; Index < Actor.BoxGeometryCorners.size(); ++Index)
			{
				XMStoreFloat3(&Actor.BoxGeometryCorners[Index], Origin +
					((Index & 1) ? Right : -Right) + ((Index & 2) ? Up : -Up) + ((Index & 4) ? Forward : -Forward));
			}
		}
	}
	Description = std::move(Actors);
	return true;
}

bool CLevel::AppendPrefab(const CWorld& World, const fs::path& Path, const XMFLOAT3& Position,
	std::vector<std::uint64_t>& NewIds, std::string& Error)
{
	NewIds.clear();
	CLevel Prefab;
	if (!Prefab.ReadPrefab(Path, Error) || !Capture(World, Error))
	{
		return false;
	}
	return AppendActorRecords(std::move(Prefab.Actors), Position, NewIds, Error);
}

const char* CLevel::GetStaticMeshPrimitiveLabel(EPlaceableActorType Type)
{
	const auto* Preset = FindStaticMeshPrimitive(Type);
	return Preset ? Preset->Label : nullptr;
}

const char* CLevel::GetStaticMeshPrimitiveLabel(const GActorObject& Actor)
{
	const auto* Preset = FindStaticMeshPrimitive(GetActorType(Actor));
	return Preset ? Preset->Label : nullptr;
}

bool CLevel::CanReplaceStaticMesh(const GActorObject& Actor)
{
	return !ShouldSkip(Actor) && IsReplaceableStaticMesh(GetActorType(Actor));
}

GActorObject* CLevel::CreateStaticMeshPrimitive(CWorld& World, EPlaceableActorType Type, float& PlacementHeight)
{
	const auto* Preset = FindStaticMeshPrimitive(Type);
	if (!Preset)
	{
		return nullptr;
	}
	FLevelActorRecord Record;
	Record.Type = Preset->LevelType;
	Record.Mesh = { Preset->Parameters, {}, true, true };
	PlacementHeight = Preset->PlacementHeight;
	return CreateLevelMeshGeometry(World, Record, {});
}

bool CLevel::ReplaceStaticMesh(const CWorld& World, const GActorObject& Actor, const fs::path& Path,
	size_t& ActorIndex, std::string& Error)
{
	if (!FindLevelActorIndex(World, Actor, ActorIndex) || ActorIndex >= Actors.size() ||
		!IsReplaceableStaticMesh(Actors[ActorIndex].Type))
	{
		Error = "Choose a static mesh actor in the current Level.";
		return false;
	}
	fs::path Absolute, Relative;
	if (!GetContentPath(Path, Absolute, Relative))
	{
		Error = "Choose a static mesh asset inside this project's Content directory.";
		return false;
	}
	auto Replacement = Actors[ActorIndex];
	Replacement.Type = ELevelActorType::StaticMesh;
	Replacement.Mesh = {{}, Relative.generic_u8string(), true, true};
	Replacement.bReplacingStaticMesh = true;
	std::string Resolved;
	if (!ValidActor(Replacement) || !ResolveMeshAsset(Replacement, Resolved))
	{
		Error = "The selected file is not a supported static mesh asset: " + Path.filename().u8string();
		return false;
	}
	Actors[ActorIndex] = std::move(Replacement);
	return true;
}

bool CLevel::ReplaceStaticMesh(const CWorld& World, const GActorObject& Actor, EPlaceableActorType Type,
	size_t& ActorIndex, std::string& Error)
{
	if (!FindLevelActorIndex(World, Actor, ActorIndex) || ActorIndex >= Actors.size() ||
		!IsReplaceableStaticMesh(Actors[ActorIndex].Type))
	{
		Error = "Choose a static mesh actor in the current Level.";
		return false;
	}
	const auto* Preset = FindStaticMeshPrimitive(Type);
	if (!Preset)
	{
		Error = "Choose a built-in static mesh primitive.";
		return false;
	}
	auto Replacement = Actors[ActorIndex];
	Replacement.Type = Preset->LevelType;
	Replacement.Mesh = { Preset->Parameters, {}, true, true };
	Replacement.bReplacingStaticMesh = true;
	if (!ValidActor(Replacement))
	{
		Error = "Could not apply the static mesh primitive to this actor.";
		return false;
	}
	Actors[ActorIndex] = std::move(Replacement);
	return true;
}

bool CLevel::CollectGameDependencies(const fs::path& LevelPath, std::vector<fs::path>& Files, std::string& Error) const
{
	Error.clear();
	std::error_code FileError;
	const auto Root = fs::canonical(FEnginePathHelper::GetProjectRootPath(), FileError);
	if (FileError)
	{
		Error = "Could not resolve the development project root.";
		return false;
	}
	const auto AbsoluteLevel = fs::canonical(LevelPath, FileError);
	const auto ContentLevel = AbsoluteLevel.lexically_relative(Root / L"Content");
	if (FileError || !IsRelativeProjectPath(ContentLevel))
	{
		Error = "The Level must reside inside the project's Content directory.";
		return false;
	}
	FLevelDependencyCollector Collector(Root, Error);
	if (!Collector.AddFile(fs::path(L"Content") / ContentLevel) || !Collector.IndexRawTextures())
	{
		return false;
	}
	// The geometry loader selects this cube as its default even in worlds without a sky actor.
	if (!Collector.AddTexture("x1_CubeMap", true, true) || !Collector.AddTexture(Settings.SkyTextureKey, true))
	{
		return false;
	}
	std::set<std::string> SkyKeys;
	if (!Settings.SkyTextureKey.empty())
	{
		SkyKeys.insert(Settings.SkyTextureKey);
	}
	for (const auto& Actor : Actors)
	{
		if (IsAssetMesh(Actor.Type))
		{
			std::string Resolved;
			if (!ResolveMeshAsset(Actor, Resolved))
			{
				Error = "Missing or invalid Content mesh for actor " + Actor.Name + ": " + Actor.Mesh.AssetPath;
				return false;
			}
			if (!Collector.AddFile(fs::path(L"Content") / fs::u8path(Actor.Mesh.AssetPath)))
			{
				Error = Actor.Name + ": " + Error;
				return false;
			}
		}
		for (const auto& Material : Actor.Materials)
		{
			if (!Material.AssetPath.empty() && (!IsAvailableMaterialAsset(Material.AssetPath) ||
				!Collector.AddFile(fs::path(L"Content") / fs::u8path(Material.AssetPath))))
			{
				Error = "Missing or invalid Content material for actor " + Actor.Name + ": " + Material.AssetPath;
				return false;
			}
			// Populate applies the serialized instance material after mesh import. Its texture keys are authoritative.
			const bool bSky = Actor.Type == ELevelActorType::Sky;
			if (!Collector.AddTexture(Material.BaseTexture, bSky) ||
				!Collector.AddTexture(Material.NormalTexture, false) || !Collector.AddTexture(Material.SpecularTexture, false))
			{
				Error = Actor.Name + ": " + Error;
				return false;
			}
			if (bSky && !Material.BaseTexture.empty())
			{
				SkyKeys.insert(Material.BaseTexture);
			}
		}
	}
	if (!Collector.AddLighting(Settings, SkyKeys))
	{
		return false;
	}
	Files.assign(Collector.Files.begin(), Collector.Files.end());
	return true;
}
#endif

bool CLevel::Capture(const CWorld& World, std::string& Error)
{
	Error.clear();
	std::vector<FLevelActorRecord> Snapshot;
	std::set<std::uint64_t> SeenIds;
	for (auto* Instance : World.GetActors())
	{
		if (!Instance || ShouldSkip(*Instance))
		{
			continue;
		}
		if (Snapshot.size() >= MaximumActorCount)
		{
			Error = "A Level can contain at most 2048 actors.";
			return false;
		}
		FLevelActorRecord A;
		A.Type = GetActorType(*Instance);
		A.Name = Instance->GetName();
		A.ActorId = Instance->GetActorId();
		A.bActorVisible = Instance->IsVisible();
		if (A.ActorId == 0 || A.ActorId >= World.NextActorId || !SeenIds.insert(A.ActorId).second)
		{
			Error = "Actor has an invalid or duplicate persistent ID: " + A.Name;
			return false;
		}
		A.Root = CaptureTransform(*Instance->GetRootComponent());
		const auto& Collision = Instance->GetBoxCollision();
		A.CollisionMode = static_cast<int>(Collision.Mode);
		A.CollisionHalfExtents = Collision.HalfExtents;
		A.CollisionOffset = Collision.Offset;
		if (A.Type == ELevelActorType::Pawn)
		{
			const auto& Runner = static_cast<const GPawn&>(*Instance).GetRunnerMovement();
			A.bRunnerEnabled = Runner.bEnabled;
			A.bUseMoveInput = Runner.bUseMoveInput;
			A.RunSpeed = Runner.RunSpeed;
			A.JumpSpeed = Runner.JumpSpeed;
			A.Gravity = Runner.Gravity;
		}
		if (IsMesh(A.Type))
		{
			if (!CaptureMesh(static_cast<GMesh&>(*Instance), A, Error))
			{
				return false;
			}
		}
		else if (IsLight(A.Type))
		{
			CaptureLight(static_cast<GLight&>(*Instance), A);
		}
		else if (A.Type == ELevelActorType::Fog)
		{
			CaptureFog(static_cast<GFog&>(*Instance), A);
		}
		else if (A.Type == ELevelActorType::Camera)
		{
			const auto& Camera = static_cast<const GCameraActor&>(*Instance);
			A.bStartup = Camera.IsStartupCamera();
			A.FieldOfViewDegrees = Camera.GetFieldOfViewDegrees();
			const auto& Follow = Camera.GetFollowSettings();
			A.bCameraFollow = Follow.bEnabled;
			A.CameraFollowOffset = Follow.Offset;
			A.CameraFollowSmoothing = Follow.Smoothing;
		}
		else if (A.Type != ELevelActorType::Actor && A.Type != ELevelActorType::TriggerVolume)
		{
			Error = "This actor type cannot yet be saved in a Level: " + A.Name;
			return false;
		}
		if (!ValidActor(A))
		{
			Error = "Actor has invalid or unsupported Level data: " + A.Name;
			return false;
		}
		Snapshot.push_back(std::move(A));
	}
	Actors = std::move(Snapshot);
	NextActorId = World.NextActorId;
	return true;
}

bool CLevel::Save(const fs::path& Path, std::string& Error, bool bReplaceExisting) const
{
	Error.clear();
	if (_wcsicmp(Path.extension().c_str(), FileExtension) != 0)
	{
		Error = "Level needs a .gylevel filename.";
		return false;
	}
	std::string Text;
	return Serialize(Text, Error, false) && WriteAtomic(Path, Text, Error, bReplaceExisting);
}

bool CLevel::MakeChangeSnapshot(std::string& Snapshot) const
{
	std::string Error;
	return Serialize(Snapshot, Error, true);
}

bool CLevel::Serialize(std::string& Text, std::string& Error, bool bForChangeDetection, std::string_view Magic) const
{
	FLevelSettings SavedSettings = Settings;
	if (bForChangeDetection)
	{
		// Navigating the viewport is not a scene edit.
		SavedSettings.CameraPosition = {};
		SavedSettings.CameraForward = {0.f, 0.f, 1.f};
		SavedSettings.CameraUp = {0.f, 1.f, 0.f};
	}
	if (!ValidSettings(SavedSettings))
	{
		Error = "Invalid Level camera or lighting settings.";
		return false;
	}
	std::ostringstream Stream;
	Stream.imbue(std::locale::classic());
	constexpr unsigned Version = IdentifiedLevelVersion;
	Stream << std::setprecision(std::numeric_limits<double>::max_digits10) << Magic << ' ' << Version << '\n';
	FLevelWriter File{Stream};
	// An undo record can hide an allocation, but its high water mark cannot make an otherwise unchanged level dirty.
	const auto SavedNextActorId = bForChangeDetection ? 0 : NextActorId;
	if (!ExchangeSettings(File, SavedSettings, Version) || !File.Fields(SavedNextActorId))
	{
		Error = "Could not write Level settings.";
		return false;
	}
	Stream << '\n' << Actors.size() << '\n';
	for (const auto& A : Actors)
	{
		FLevelActorRecord Stationary;
		const auto* Record = &A;
		if (bForChangeDetection && A.bAnimatePosition)
		{
			Stationary = A;
			Stationary.Root.Position.x = A.AuthoredPointPositionX[0];
			Stationary.Component.Position.x = A.AuthoredPointPositionX[1];
			Stationary.LightMesh.Position.x = A.AuthoredPointPositionX[2];
			Stationary.PointPhase = 0.f;
			Record = &Stationary;
		}
		Stream << ActorTypes[static_cast<size_t>(A.Type)];
		if (!ExchangeActor(File, *Record) || !ExchangeGameplay(File, *Record) || !ExchangeIdentifiedActor(File, *Record))
		{
			Error = "Could not write Level actor: " + A.Name;
			return false;
		}
		if (IsMesh(A.Type))
		{
			Stream << ' ' << A.Materials.size();
			for (const auto& Material : A.Materials)
			{
				Stream << '\n';
				if (!ExchangeMaterial(File, Material))
				{
					Error = "Could not write Level material for actor: " + A.Name;
					return false;
				}
			}
		}
		Stream << '\n';
	}
	Text = Stream.str();
	if (Text.size() > MaxLevelBytes)
	{
		Error = "Level file would exceed 16 MiB.";
		return false;
	}
	return true;
}

bool CLevel::Load(const fs::path& Path, std::string& Error)
{
	return ReadAsset(Path, FileExtension, "GYLEVEL", Error);
}

bool CLevel::ReadAsset(const fs::path& Path, std::wstring_view Extension, std::string_view AssetMagic, std::string& Error)
{
	Error.clear();
	std::error_code FileError;
	const auto Size = fs::file_size(Path, FileError);
	if (_wcsicmp(Path.extension().c_str(), std::wstring(Extension).c_str()) != 0 || FileError || Size == 0 || Size > MaxLevelBytes)
	{
		Error = "Level file is missing, empty, or larger than 16 MiB.";
		return false;
	}
	std::ifstream Input(Path, std::ios::binary);
	std::string Text(static_cast<size_t>(Size), '\0');
	if (!Input.read(Text.data(), static_cast<std::streamsize>(Text.size())) || Input.peek() != std::char_traits<char>::eof())
	{
		Error = "Could not read a complete Level file.";
		return false;
	}
	std::istringstream Stream(std::move(Text));
	Stream.imbue(std::locale::classic());
	std::string Magic;
	unsigned Version = 0;
	if (!(Stream >> Magic >> Version) || Magic != AssetMagic ||
		Version < LegacyLevelVersion || Version > IdentifiedLevelVersion ||
		(AssetMagic != "GYLEVEL" && Version != IdentifiedLevelVersion))
	{
		Error = "Invalid or unsupported Level file format.";
		return false;
	}
	FLevelReader File{Stream};
	FLevelSettings LoadedSettings;
	std::uint64_t LoadedNextActorId = 0;
	size_t Count = 0;
	if (!ExchangeSettings(File, LoadedSettings, Version) || !ValidSettings(LoadedSettings) ||
		(Version >= IdentifiedLevelVersion && (!File.Fields(LoadedNextActorId) || LoadedNextActorId == 0 ||
			LoadedNextActorId > FirstRuntimeActorId)) ||
		!File.Fields(Count) || Count > MaximumActorCount)
	{
		Error = "Invalid Level settings or actor count.";
		return false;
	}
	std::vector<FLevelActorRecord> LoadedActors(Count);
	if (Version < IdentifiedLevelVersion)
	{
		LoadedNextActorId = Count + 1;
	}
	std::set<std::uint64_t> SeenIds;
	bool bHasStartupCamera = false;
	bool bHasStartupPawn = false;
	for (size_t Index = 0; Index < Count; ++Index)
	{
		auto& Actor = LoadedActors[Index];
		if (!ReadActor(File, Actor, Version))
		{
			Error = "Invalid or unsupported Level actor record " + std::to_string(Index + 1) + ".";
			return false;
		}
		if (Version < IdentifiedLevelVersion)
		{
			Actor.ActorId = Index + 1;
		}
		if (Actor.ActorId == 0 || Actor.ActorId >= LoadedNextActorId || !SeenIds.insert(Actor.ActorId).second)
		{
			Error = "Invalid or duplicate Actor ID in record " + std::to_string(Index + 1) + ".";
			return false;
		}
		if (Actor.bStartup)
		{
			bool& bHasStartupActor = Actor.Type == ELevelActorType::Pawn ? bHasStartupPawn : bHasStartupCamera;
			if (bHasStartupActor)
			{
				Error = "A Level can have only one startup Pawn and one startup Camera.";
				return false;
			}
			bHasStartupActor = true;
		}
	}
	Stream >> std::ws;
	if (!Stream.eof())
	{
		Error = "Unexpected data at the end of the Level file.";
		return false;
	}
	Settings = std::move(LoadedSettings);
	Actors = std::move(LoadedActors);
	NextActorId = LoadedNextActorId;
	return true;
}

bool CLevel::Populate(CWorld& World, std::string& Error) const
{
	Error.clear();
	std::vector<std::string> ResolvedAssets(Actors.size());
	for (size_t Index = 0; Index < Actors.size(); ++Index)
	{
		const auto& A = Actors[Index];
		if (IsAssetMesh(A.Type) && !ResolveMeshAsset(A, ResolvedAssets[Index]))
		{
			Error = "Missing or invalid Content mesh for actor " + A.Name + ": " + A.Mesh.AssetPath;
			return false;
		}
		for (const auto& Material : A.Materials)
		{
			if (!IsAvailableMaterialAsset(Material.AssetPath))
			{
				Error = "Missing or invalid Content material for actor " + A.Name + ": " + Material.AssetPath;
				return false;
			}
		}
	}
	for (size_t Index = 0; Index < Actors.size(); ++Index)
	{
		const auto& A = Actors[Index];
		GActorObject* Instance = nullptr;
		if (IsMesh(A.Type))
		{
			Instance = PopulateMesh(World, A, ResolvedAssets[Index]);
		}
		else if (IsLight(A.Type))
		{
			Instance = PopulateLight(World, A);
		}
		else if (A.Type == ELevelActorType::Fog)
		{
			Instance = PopulateFog(World, A);
		}
		else if (A.Type == ELevelActorType::Actor || A.Type == ELevelActorType::TriggerVolume)
		{
			Instance = A.Type == ELevelActorType::TriggerVolume ?
				World.CreateActorObject<GTriggerVolume>() : World.CreateActorObject<GActorObject>();
			ApplyTransform(*Instance->GetRootComponent(), A.Root);
		}
		else if (A.Type == ELevelActorType::Camera)
		{
			auto* Camera = World.CreateActorObject<GCameraActor>();
			ApplyTransform(*Camera->GetRootComponent(), A.Root);
			Camera->SetFieldOfViewDegrees(A.FieldOfViewDegrees);
			auto& Follow = Camera->GetFollowSettings();
			Follow.bEnabled = A.bCameraFollow;
			Follow.Offset = A.CameraFollowOffset;
			Follow.Smoothing = A.CameraFollowSmoothing;
			if (A.bStartup)
			{
				World.SetStartupActor(Camera, true);
			}
			Instance = Camera;
		}
		if (!Instance)
		{
			Error = "Could not recreate actor and its material slots: " + A.Name;
			return false;
		}
		Instance->Rename(A.Name);
		Instance->ActorId = A.ActorId;
		Instance->SetVisible(A.bActorVisible);
		auto& Collision = Instance->GetBoxCollision();
		Collision.Mode = static_cast<EBoxCollisionMode>(A.CollisionMode);
		Collision.HalfExtents = A.CollisionHalfExtents;
		Collision.Offset = A.CollisionOffset;
		if (A.Type == ELevelActorType::Pawn)
		{
			auto& Runner = static_cast<GPawn&>(*Instance).GetRunnerMovement();
			Runner.bEnabled = A.bRunnerEnabled;
			Runner.bUseMoveInput = A.bUseMoveInput;
			Runner.RunSpeed = A.RunSpeed;
			Runner.JumpSpeed = A.JumpSpeed;
			Runner.Gravity = A.Gravity;
		}
	}
	World.NextActorId = NextActorId;
	return true;
}
