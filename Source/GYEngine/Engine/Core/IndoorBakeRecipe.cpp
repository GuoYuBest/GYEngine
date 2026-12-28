#include "IndoorBakeRecipe.h"
#include "World.h"
#include "../Actor/Light/Core/Light.h"
#include "../Actor/Light/ParallelLight.h"
#include "../Actor/Sky/Sky.h"
#include "../Component/Light/Core/LightComponent.h"
#include "../Component/Mesh/Core/MeshComponent.h"
#include "../Mesh/BoxMesh.h"
#include "../Mesh/PlaneMesh.h"
#include "../Mesh/Core/Material/Material.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <vector>

namespace
{
	constexpr uint32_t AuthoredDdsMagic = 0x31494747;
	constexpr uint32_t Float4Format = 10;
	constexpr uint32_t Texture3DDimension = 4;
	constexpr uintmax_t BundleBytes = 148 + 28 * 16 * 168 * 8;
	constexpr float AxisTolerance = 1.e-5f;
	constexpr size_t MaxRecipeSize = 32768;
	constexpr size_t MaxSurfaces = 64;

	struct FIndoorSurfaceRecord
	{
		std::string Name;
		XMFLOAT3 Center{};
		XMFLOAT3 Size{};
		XMFLOAT3 Albedo{};
		bool bFloor = false;
	};

	struct FIndoorSceneRecipe
	{
		XMFLOAT3 TowardSun{};
		XMFLOAT3 SunIntensity{};
		std::vector<FIndoorSurfaceRecord> Surfaces;
	};

	bool IsFinite(const XMFLOAT3& Value)
	{
		return std::isfinite(Value.x) && std::isfinite(Value.y) && std::isfinite(Value.z);
	}

	bool IsValidBounds(const FIndoorBakeBounds& Bounds)
	{
		return IsFinite(Bounds.Min) && IsFinite(Bounds.Max) &&
			Bounds.Max.x - Bounds.Min.x >= 0.1f &&
			Bounds.Max.y - Bounds.Min.y >= 0.1f && Bounds.Max.z - Bounds.Min.z >= 0.1f;
	}

	bool IsAxis(const XMFLOAT3& Direction, float X, float Y, float Z)
	{
		return std::abs(Direction.x - X) <= AxisTolerance &&
			std::abs(Direction.y - Y) <= AxisTolerance && std::abs(Direction.z - Z) <= AxisTolerance;
	}

	void WriteVector(std::ostream& Stream, const XMFLOAT3& Value)
	{
		Stream << Value.x << ", " << Value.y << ", " << Value.z;
	}

	const CMaterial* GetDiffuseBakeMaterial(CMeshComponent& Mesh)
	{
		const auto* Materials = Mesh.GetMaterials();
		if (Materials->size() != 1 || !Materials->front())
		{
			return nullptr;
		}
		const auto* Material = Materials->front();
		const auto Metallic = Material->GetMetallicity();
		return Material->GetMaterialType() == EMaterialType::PBR &&
			Material->GetMaterialDisplayStatus() == TriangleDisplay &&
			Material->GetBaseColorIndexKey().empty() &&
			Material->GetNormalIndexKey().empty() &&
			Metallic.x == 0.f && Metallic.y == 0.f && Metallic.z == 0.f ? Material : nullptr;
	}

	bool WriteSurface(std::ostream& Stream, GMesh& Actor, std::string& Error)
	{
		auto* Mesh = Actor.GetMeshComponent();
		if (!Mesh || !Mesh->IsVisible() || Mesh->GetRenderLayerType() == RENDERLAYER_BACKGROUND ||
			Mesh->GetRenderLayerType() == RENDERLAYER_OPERATION_HANDLE ||
			Mesh->GetRenderLayerType() == RENDERLAYER_OPERATION_HANDLE_ROT_PLANE)
		{
			return true;
		}
		const bool bFloor = dynamic_cast<GPlaneMesh*>(&Actor) != nullptr;
		const bool bBox = dynamic_cast<GBoxMesh*>(&Actor) != nullptr;
		const auto* Material = GetDiffuseBakeMaterial(*Mesh);
		if ((!bFloor && !bBox) || !Material || !Mesh->IsCastShadow() ||
			!IsAxis(Mesh->GetRightVector(), 1.f, 0.f, 0.f) ||
			!IsAxis(Mesh->GetUPVector(), 0.f, 1.f, 0.f) ||
			!IsAxis(Mesh->GetForwardVector(), 0.f, 0.f, 1.f))
		{
			Error = "Bake surfaces must be unrotated shadow-casting boxes or floor planes with flat nonmetal PBR materials.";
			return false;
		}

		BoundingBox Bounds;
		Bounds.Extents = XMFLOAT3(-1.f, -1.f, -1.f);
		Mesh->GetBoundingBox(Bounds);
		const auto Position = Mesh->GetPosition();
		const auto Scale = Mesh->GetScale();
		const XMFLOAT3 Center(Position.x + float(Bounds.Center.x * Scale.x),
			Position.y + float(Bounds.Center.y * Scale.y), Position.z + float(Bounds.Center.z * Scale.z));
		const XMFLOAT3 Size(float(2.f * Bounds.Extents.x * Scale.x),
			float(2.f * Bounds.Extents.y * Scale.y), float(2.f * Bounds.Extents.z * Scale.z));
		const auto Albedo = Material->GetBaseColor();
		const XMFLOAT3 Color(Albedo.x, Albedo.y, Albedo.z);
		if (!IsFinite(Center) || !IsFinite(Size) || !IsFinite(Color) || Size.x <= 0.f || Size.z <= 0.f ||
			Scale.y <= 0.f || (bBox && Size.y <= 0.f) || Color.x < 0.f || Color.x > 1.f ||
			Color.y < 0.f || Color.y > 1.f || Color.z < 0.f || Color.z > 1.f)
		{
			Error = "Bake surface has invalid dimensions, scale or albedo.";
			return false;
		}

		Stream << (bFloor ? "GY_INDOOR_FLOOR" : "GY_INDOOR_BOX") << "(\"Surface\", ";
		WriteVector(Stream, Center);
		Stream << ", " << Size.x << ", ";
		if (bBox)
		{
			Stream << Size.y << ", ";
		}
		Stream << Size.z << ", ";
		WriteVector(Stream, Color);
		Stream << ")\n";
		return true;
	}

	bool BuildRecipe(const CWorld& World, const FIndoorBakeBounds& Bounds, std::string& Recipe, std::string& Error)
	{
		if (!IsValidBounds(Bounds))
		{
			Error = "Bake bounds need finite coordinates and at least 0.1 units per axis.";
			return false;
		}

		std::ostringstream Stream;
		Stream.imbue(std::locale::classic());
		Stream << std::setprecision(std::numeric_limits<float>::max_digits10) << "GY_INDOOR_BOUNDS(";
		WriteVector(Stream, Bounds.Min);
		Stream << ", ";
		WriteVector(Stream, Bounds.Max);
		Stream << ")\n";
		bool bFoundSun = false;
		for (auto* Actor : World.GetActors())
		{
			if (auto* Light = dynamic_cast<GLight*>(Actor))
			{
				auto* Component = const_cast<CLightComponent*>(Light->GetLightComponent());
				if (!Component)
				{
					continue;
				}
				const auto Value = Component->GetLightIntensity();
				const XMFLOAT3 Intensity(float(Value.x), float(Value.y), float(Value.z));
				if (!IsFinite(Intensity) || Intensity.x < 0.f || Intensity.y < 0.f || Intensity.z < 0.f)
				{
					Error = "Bake scene light intensity must be finite and nonnegative.";
					return false;
				}
				if (Intensity.x == 0.f && Intensity.y == 0.f && Intensity.z == 0.f)
				{
					continue;
				}
				const auto Forward = Component->GetForwardVector();
				if (bFoundSun || Component->GetLightType() != ELightType::DirectionalLight || !IsFinite(Forward))
				{
					Error = "Bake scene needs exactly one active directional light.";
					return false;
				}
				bFoundSun = true;
				Stream << "GY_INDOOR_SUN(";
				WriteVector(Stream, XMFLOAT3(-Forward.x, -Forward.y, -Forward.z));
				Stream << ", ";
				WriteVector(Stream, Intensity);
				Stream << ")\n";
			}
		}
		if (!bFoundSun)
		{
			Error = "Bake scene needs exactly one active directional light.";
			return false;
		}

		size_t SurfaceCount = 0;
		for (auto* Actor : World.GetActors())
		{
			if (auto* Mesh = dynamic_cast<GMesh*>(Actor))
			{
				const auto SurfaceStart = Stream.tellp();
				if (!WriteSurface(Stream, *Mesh, Error))
				{
					return false;
				}
				if (Stream.tellp() != SurfaceStart && ++SurfaceCount > MaxSurfaces)
				{
					Error = "Bake scene supports at most 64 surfaces.";
					return false;
				}
			}
		}
		if (SurfaceCount == 0)
		{
			Error = "Bake scene needs at least one supported surface.";
			return false;
		}
		Recipe = Stream.str();
		return true;
	}

	uint64_t Fingerprint(const std::string& Recipe)
	{
		uint64_t Value = 0xcbf29ce484222325ull;
		for (unsigned char Byte : Recipe)
		{
			Value = (Value ^ Byte) * 0x100000001b3ull;
		}
		return Value;
	}

	bool ReadBundle(const std::filesystem::path& Path, FIndoorBakeBounds& Bounds, uint64_t& RecipeHash, std::string& Error)
	{
		// DDS metadata positions are counted from the initial file magic.
		std::array<uint32_t, 37> Header{};
		std::error_code SizeError;
		std::ifstream Stream(Path, std::ios::binary);
		if (!Stream.read(reinterpret_cast<char*>(Header.data()), sizeof(Header)) ||
			std::filesystem::file_size(Path, SizeError) != BundleBytes || SizeError ||
			Header[0] != 0x20534444 || Header[1] != 124 || Header[3] != 16 || Header[4] != 28 ||
			Header[6] != 168 || Header[7] != 1 || Header[8] != AuthoredDdsMagic ||
			Header[21] != 0x30315844 || Header[32] != Float4Format ||
			Header[33] != Texture3DDimension || Header[35] != 1)
		{
			Error = "The indoor bake file is missing or has invalid volume metadata.";
			return false;
		}
		float Extents[6]{};
		std::memcpy(Extents, &Header[9], sizeof(Extents));
		FIndoorBakeBounds Decoded{ XMFLOAT3(Extents[0], Extents[1], Extents[2]),
			XMFLOAT3(Extents[3], Extents[4], Extents[5]) };
		if (!IsValidBounds(Decoded))
		{
			Error = "The indoor bake file has invalid bounds.";
			return false;
		}
		Bounds = Decoded;
		RecipeHash = uint64_t(Header[15]) | (uint64_t(Header[16]) << 32);
		return true;
	}

	bool ReadVector(std::istream& Stream, XMFLOAT3& Value)
	{
		return (Stream >> Value.x >> Value.y >> Value.z) && IsFinite(Value);
	}

	bool IsSameVector(const XMFLOAT3& Left, const XMFLOAT3& Right)
	{
		return Left.x == Right.x && Left.y == Right.y && Left.z == Right.z;
	}

	bool ParseSceneRecipe(const std::string& Source, const FIndoorBakeBounds& ExpectedBounds,
		FIndoorSceneRecipe& Scene)
	{
		std::istringstream Recipe(Source);
		bool bFoundBounds = false;
		bool bFoundSun = false;
		std::string Line;
		while (std::getline(Recipe, Line))
		{
			const auto Start = Line.find('(');
			if (Start == std::string::npos || Line.back() != ')')
			{
				return false;
			}
			const auto Record = Line.substr(0, Start);
			auto ArgumentText = Line.substr(Start + 1, Line.size() - Start - 2);
			std::replace(ArgumentText.begin(), ArgumentText.end(), ',', ' ');
			std::istringstream Arguments(ArgumentText);
			Arguments.imbue(std::locale::classic());
			if (Record == "GY_INDOOR_BOUNDS" && !bFoundBounds)
			{
				FIndoorBakeBounds Bounds;
				if (!ReadVector(Arguments, Bounds.Min) || !ReadVector(Arguments, Bounds.Max) ||
					!IsSameVector(Bounds.Min, ExpectedBounds.Min) || !IsSameVector(Bounds.Max, ExpectedBounds.Max))
				{
					return false;
				}
				bFoundBounds = true;
			}
			else if (Record == "GY_INDOOR_SUN" && !bFoundSun)
			{
				if (!ReadVector(Arguments, Scene.TowardSun) || !ReadVector(Arguments, Scene.SunIntensity) ||
					Scene.SunIntensity.x < 0.f || Scene.SunIntensity.y < 0.f || Scene.SunIntensity.z < 0.f)
				{
					return false;
				}
				const XMVECTOR TowardSun = XMLoadFloat3(&Scene.TowardSun);
				const float LengthSquared = XMVectorGetX(XMVector3LengthSq(TowardSun));
				if (!std::isfinite(LengthSquared) || LengthSquared < 1.e-6f)
				{
					return false;
				}
				// The bake uses the normalized direction. The bundle fingerprint still covers the raw recipe bytes.
				XMStoreFloat3(&Scene.TowardSun, XMVector3Normalize(TowardSun));
				bFoundSun = true;
			}
			else if (Record == "GY_INDOOR_BOX" || Record == "GY_INDOOR_FLOOR")
			{
				FIndoorSurfaceRecord Surface;
				Surface.bFloor = Record == "GY_INDOOR_FLOOR";
				if (!(Arguments >> std::quoted(Surface.Name)) || !ReadVector(Arguments, Surface.Center))
				{
					return false;
				}
				if (Surface.bFloor)
				{
					Arguments >> Surface.Size.x >> Surface.Size.z;
				}
				else if (!ReadVector(Arguments, Surface.Size))
				{
					return false;
				}
				if (!IsFinite(Surface.Size) || Surface.Size.x <= 0.f || Surface.Size.z <= 0.f ||
					(!Surface.bFloor && Surface.Size.y <= 0.f) ||
					!ReadVector(Arguments, Surface.Albedo) || Surface.Albedo.x < 0.f || Surface.Albedo.x > 1.f ||
					Surface.Albedo.y < 0.f || Surface.Albedo.y > 1.f || Surface.Albedo.z < 0.f || Surface.Albedo.z > 1.f ||
					Scene.Surfaces.size() >= MaxSurfaces)
				{
					return false;
				}
				Scene.Surfaces.push_back(std::move(Surface));
			}
			else
			{
				return false;
			}
			if (!(Arguments >> std::ws).eof())
			{
				return false;
			}
		}
		return bFoundBounds && bFoundSun && !Scene.Surfaces.empty();
	}

	bool ReadMatchingRecipe(const std::filesystem::path& Path, uint64_t RecipeHash, const FIndoorBakeBounds& Bounds,
		FIndoorSceneRecipe& Scene, std::string& Error)
	{
		auto RecipePath = Path;
		RecipePath.replace_extension(".inl");
		std::error_code SizeError;
		const auto RecipeBytes = std::filesystem::file_size(RecipePath, SizeError);
		if (SizeError || RecipeBytes == 0 || RecipeBytes > MaxRecipeSize)
		{
			Error = "The baked DDS needs its matching authored .inl recipe beside it.";
			return false;
		}
		std::ifstream Stream(RecipePath, std::ios::binary);
		std::string Source(static_cast<size_t>(RecipeBytes), '\0');
		if (!Stream.read(Source.data(), static_cast<std::streamsize>(Source.size())) ||
			Fingerprint(Source) != RecipeHash || !ParseSceneRecipe(Source, Bounds, Scene))
		{
			Error = "The authored indoor recipe is invalid or does not match this baked DDS.";
			return false;
		}
		return true;
	}

	bool NearlyEqualVector(const XMFLOAT3& Left, const XMFLOAT3& Right)
	{
		constexpr float Tolerance = 1.e-5f;
		return std::abs(Left.x - Right.x) <= Tolerance &&
			std::abs(Left.y - Right.y) <= Tolerance && std::abs(Left.z - Right.z) <= Tolerance;
	}

	bool IsEquivalentScene(const FIndoorSceneRecipe& Current, const FIndoorSceneRecipe& Baked)
	{
		if (!NearlyEqualVector(Current.TowardSun, Baked.TowardSun) ||
			!NearlyEqualVector(Current.SunIntensity, Baked.SunIntensity) ||
			Current.Surfaces.size() != Baked.Surfaces.size())
		{
			return false;
		}
		return std::equal(Current.Surfaces.begin(), Current.Surfaces.end(), Baked.Surfaces.begin(),
			[](const FIndoorSurfaceRecord& Left, const FIndoorSurfaceRecord& Right)
			{
				return Left.bFloor == Right.bFloor && NearlyEqualVector(Left.Center, Right.Center) &&
					NearlyEqualVector(Left.Size, Right.Size) && NearlyEqualVector(Left.Albedo, Right.Albedo);
			});
	}

	FIndoorSceneRecipe GetBuiltInSceneRecipe(bool bAlternate)
	{
		FIndoorSceneRecipe Scene;
#define GY_INDOOR_BOUNDS(MinX, MinY, MinZ, MaxX, MaxY, MaxZ)
#define GY_INDOOR_LIGHT(Pitch, Yaw, Intensity) \
		XMStoreFloat3(&Scene.TowardSun, XMVector3TransformNormal( \
			XMVectorSet(0.f, 0.f, -1.f, 0.f), XMMatrixRotationRollPitchYaw( \
				XMConvertToRadians(float(Pitch)), XMConvertToRadians(float(Yaw)), 0.f))); \
		Scene.SunIntensity = XMFLOAT3(float(Intensity), float(Intensity), float(Intensity));
#define GY_INDOOR_FLOOR(Name, X, Y, Z, Width, Depth, R, G, B) \
		Scene.Surfaces.push_back({ Name, {float(X), float(Y), float(Z)}, \
			{float(Width), 0.f, float(Depth)}, {float(R), float(G), float(B)}, true });
#define GY_INDOOR_BOX(Name, X, Y, Z, DX, DY, DZ, R, G, B) \
		Scene.Surfaces.push_back({ Name, {float(X), float(Y), float(Z)}, \
			{float(DX), float(DY), float(DZ)}, {float(R), float(G), float(B)}, false });
		if (bAlternate)
		{
#include "IndoorAlternateLayout.inl"
		}
		else
		{
#include "IndoorCornerLayout.inl"
		}
#undef GY_INDOOR_BOX
#undef GY_INDOOR_FLOOR
#undef GY_INDOOR_LIGHT
#undef GY_INDOOR_BOUNDS
		return Scene;
	}

	void SpawnScene(CWorld& World, const FIndoorSceneRecipe& Scene)
	{
		auto* Light = World.CreateActorObject<GParallelLight>();
		Light->Rename("Indoor Baked Key Light");
		Light->SetPosition(XMFLOAT3(0.f, 75.f, -80.f));
		Light->SetLightIntensity(fvector_3d(Scene.SunIntensity.x, Scene.SunIntensity.y, Scene.SunIntensity.z));
		const XMVECTOR Forward = XMVectorNegate(XMLoadFloat3(&Scene.TowardSun));
		const XMVECTOR ReferenceUp = std::abs(XMVectorGetY(Forward)) < .99f ?
			XMVectorSet(0.f, 1.f, 0.f, 0.f) : XMVectorSet(0.f, 0.f, 1.f, 0.f);
		const XMVECTOR Right = XMVector3Normalize(XMVector3Cross(ReferenceUp, Forward));
		XMFLOAT3 ForwardVector, RightVector, UpVector;
		XMStoreFloat3(&ForwardVector, Forward);
		XMStoreFloat3(&RightVector, Right);
		XMStoreFloat3(&UpVector, XMVector3Cross(Forward, Right));
		// Keep the light and its child transforms in the same orthonormal frame.
		Light->GetRootComponent()->SetRotationBasis(RightVector, UpVector, ForwardVector);
		World.CreateActorObject<GSky>()->Rename("Indoor Bake Sky");

		for (const auto& Surface : Scene.Surfaces)
		{
			// Share unit geometry of each kind and retain the recipe dimensions as a transform.
			GMesh* Mesh;
			if (Surface.bFloor)
			{
				auto* Floor = World.CreateActorObject<GPlaneMesh>();
				Floor->CreateMesh(1.f, 1.f, 2, 2);
				Mesh = Floor;
			}
			else
			{
				auto* Box = World.CreateActorObject<GBoxMesh>();
				Box->CreateMesh(1.f, 1.f, 1.f);
				Mesh = Box;
			}
			Mesh->Rename(Surface.Name);
			Mesh->SetPosition(Surface.Center);
			Mesh->SetScale(fvector_3d(Surface.Size.x, Surface.bFloor ? 1.f : Surface.Size.y, Surface.Size.z));
			auto* Material = Mesh->GetMaterials()->front();
			Material->SetMaterialType(EMaterialType::PBR);
			Material->SetBaseColor(fvector_4d(Surface.Albedo.x, Surface.Albedo.y, Surface.Albedo.z, 1.f));
			Material->SetRoughness(Surface.bFloor ? 0.8f : 0.7f);
			Material->SetMetallicity(0.f);
		}
	}
}

bool FIndoorBakeRecipe::Export(const CWorld& World, const FIndoorBakeBounds& Bounds,
	const std::filesystem::path& Path, std::string& Error)
{
	std::string Recipe;
	if (!BuildRecipe(World, Bounds, Recipe, Error))
	{
		return false;
	}
	std::ofstream Stream(Path, std::ios::binary | std::ios::trunc);
	Stream << Recipe;
	Stream.close();
	if (!Stream)
	{
		Error = "Could not write the indoor bake recipe.";
		return false;
	}
	return true;
}

bool FIndoorBakeRecipe::ReadBundleBounds(const std::filesystem::path& Path, FIndoorBakeBounds& Bounds, std::string& Error)
{
	uint64_t RecipeHash = 0;
	return ReadBundle(Path, Bounds, RecipeHash, Error);
}

bool FIndoorBakeRecipe::ValidateBundle(const CWorld& World, const std::filesystem::path& Path,
	FIndoorBakeBounds& Bounds, std::string& Error)
{
	FIndoorBakeBounds Decoded;
	uint64_t RecipeHash = 0;
	std::string Recipe;
	if (!ReadBundle(Path, Decoded, RecipeHash, Error) || !BuildRecipe(World, Decoded, Recipe, Error))
	{
		return false;
	}
	if (Fingerprint(Recipe) != RecipeHash)
	{
		FIndoorSceneRecipe Current;
		FIndoorSceneRecipe Baked;
		if (!ReadMatchingRecipe(Path, RecipeHash, Decoded, Baked, Error))
		{
			return false;
		}
		if (!ParseSceneRecipe(Recipe, Decoded, Current) || !IsEquivalentScene(Current, Baked))
		{
			Error = "This bake belongs to a different scene state. Restore its layout or bake the current scene.";
			return false;
		}
	}
	Bounds = Decoded;
	return true;
}

bool FIndoorBakeRecipe::PopulateBundleScene(CWorld& World, const std::filesystem::path& Path,
	FIndoorBakeBounds& Bounds, std::string& Error)
{
	uint64_t RecipeHash = 0;
	FIndoorSceneRecipe Scene;
	if (!ReadBundle(Path, Bounds, RecipeHash, Error) || !ReadMatchingRecipe(Path, RecipeHash, Bounds, Scene, Error))
	{
		return false;
	}
	SpawnScene(World, Scene);
	return true;
}

bool FIndoorBakeRecipe::MatchesBuiltInLayout(const CWorld& World, bool bAlternate)
{
	const FIndoorBakeBounds Bounds;
	std::string Recipe;
	std::string Error;
	FIndoorSceneRecipe Current;
	return BuildRecipe(World, Bounds, Recipe, Error) && ParseSceneRecipe(Recipe, Bounds, Current) &&
		IsEquivalentScene(Current, GetBuiltInSceneRecipe(bAlternate));
}
