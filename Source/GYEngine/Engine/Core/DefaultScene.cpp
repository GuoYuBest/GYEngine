#include "DefaultScene.h"
#include "World.h"
#include "Camera.h"
#include "Core/Path/EnginePath.h"
#include "../Actor/Light/ParallelLight.h"
#include "../Actor/Sky/Fog.h"
#include "../Actor/Sky/Sky.h"
#include "../Component/Mesh/Core/MeshComponentType.h"
#include "../Debug/Log/SimpleLog.h"
#include "../Math/EngineMath.h"
#include "../Mesh/BoxMesh.h"
#include "../Mesh/Core/Material/Material.h"
#include "../Mesh/CustomMesh.h"
#include "../Mesh/CylinderMesh.h"
#include "../Mesh/PlaneMesh.h"
#include "../Mesh/PyramidMesh.h"
#include "../Mesh/SkinnedMesh.h"
#include "../Mesh/SphereMesh.h"
#include "../Mesh/TorusMesh.h"

void PopulateDefaultScene(CWorld& World)
{
	//灯光生成
	if (GParallelLight* ParallelLight = World.CreateActorObject<GParallelLight>())
	{
		ParallelLight->Rename("Key Light");
		ParallelLight->SetPosition(XMFLOAT3(10.f, -10.f, 10.f));
		// guoyu:默认主光保持固定，方便观察材质和动画的受光变化。
		ParallelLight->SetRotation(fvector_3d(30.f, 0.f, 0.f));
		ParallelLight->SetScale(fvector_3d(1));
		ParallelLight->SetLightIntensity(fvector_3d(1.1f,1.1f,1.1f));
	}

	auto FirstMaterial = [](GMesh& Mesh) -> CMaterial*
	{
		const auto* Materials = Mesh.GetMaterials();
		return Materials && !Materials->empty() ? Materials->front() : nullptr;
	};

	constexpr float FloorHeight = -7.3f;
	if (GPlaneMesh* Ground = World.CreateActorObject<GPlaneMesh>())
	{
		Ground->Rename("Gallery Floor");
		Ground->CreateMesh(4.f, 3.f, 20, 20);
		Ground->SetPosition(XMFLOAT3(0.f, FloorHeight, 0.f));
		Ground->SetScale(fvector_3d(50.f, 1.f, 50.f));
		Ground->SetPickup(false);
		if (CMaterial* Material = FirstMaterial(*Ground))
		{
			Material->SetMaterialType(EMaterialType::Lambert);
			Material->SetBaseColor(fvector_4d(0.50f, 0.46f, 0.41f, 1.f));
		}
	}

	// guoyu:主景与配景分布在不同深度，给近景留出空间并保留材质展示。
	if (GTorusMesh* BrickRing = World.CreateActorObject<GTorusMesh>())
	{
		BrickRing->Rename("Brick Ring");
		BrickRing->CreateMesh(5.35f, 1.05f, 48, 24);
		BrickRing->SetPosition(XMFLOAT3(13.9f, -1.4f, 20.5f));
		BrickRing->GActorObject::SetRotation(frotator(65.f, -16.f, -10.f));
		if (CMaterial* Material = FirstMaterial(*BrickRing))
		{
			Material->SetMaterialType(EMaterialType::HalfLambert);
			Material->SetBaseColor("Zhuan");
			Material->SetNormal("Zhuan_NRM");
		}
	}

	if (GCustomMesh* Relief = World.CreateActorObject<GCustomMesh>())
	{
		Relief->Rename("Carved Relief");
		Relief->CreateMesh(FEnginePathHelper::GetEngineContentPath() + "/ShowcaseMesh.fbx");
		Relief->SetPosition(XMFLOAT3(-16.5f, -10.93f, 2.f));
		Relief->SetScale(fvector_3d(0.65f));
		Relief->GActorObject::SetRotation(frotator(0.f, 18.f, 0.f));
		if (CMaterial* Material = FirstMaterial(*Relief))
		{
			Material->SetMaterialType(EMaterialType::HalfLambert);
			Material->SetBaseColor(fvector_4d(0.66f, 0.60f, 0.49f, 1.f));
		}
	}

	if (GSphereMesh* Glass = World.CreateActorObject<GSphereMesh>())
	{
		Glass->Rename("Glass Orb");
		Glass->SetMeshRenderLayerType(EMeshRenderLayerType::RENDERLAYER_OPAQUE_REFLECTOR);
		Glass->CreateMesh(1.45f, 64, 48);
		Glass->SetPosition(XMFLOAT3(5.8f, FloorHeight + 1.45f, -1.6f));
		if (CMaterial* Material = FirstMaterial(*Glass))
		{
			Material->SetMaterialType(EMaterialType::Transparency);
			Material->SetBaseColor(fvector_4d(0.f));
			Material->SetTransparency(1.f);
			Material->SetDynamicReflection(true);
			Material->SetRoughness(0.01f);
			Material->SetFresnelF0(fvector_3d(0.5f));
			Material->SetSpecular(fvector_3d(1.f));
			Material->SetRefractiveValue(1.11f);
		}
	}

	if (GSphereMesh* Brass = World.CreateActorObject<GSphereMesh>())
	{
		Brass->Rename("Brass Orb");
		Brass->CreateMesh(1.75f, 40, 32);
		Brass->SetPosition(XMFLOAT3(-18.5f, FloorHeight + 1.75f, 21.7f));
		if (CMaterial* Material = FirstMaterial(*Brass))
		{
			Material->SetMaterialType(EMaterialType::PBR);
			Material->SetBaseColor(fvector_4d(0.79f, 0.57f, 0.31f, 1.f));
			Material->SetRoughness(0.28f);
			Material->SetMetallicity(0.82f);
		}
	}

	if (GCylinderMesh* Column = World.CreateActorObject<GCylinderMesh>())
	{
		Column->Rename("Short Column");
		Column->CreateMesh(1.1f, 1.35f, 1.9f, 32, 4);
		Column->SetPosition(XMFLOAT3(1.7f, FloorHeight + 0.95f, 20.f));
		if (CMaterial* Material = FirstMaterial(*Column))
		{
			Material->SetMaterialType(EMaterialType::HalfLambert);
			Material->SetBaseColor(fvector_4d(0.45f, 0.47f, 0.52f, 1.f));
		}
	}

	constexpr float PedestalHeight = 1.3f;
	if (GBoxMesh* Pedestal = World.CreateActorObject<GBoxMesh>())
	{
		Pedestal->Rename("Stone Plinth");
		Pedestal->CreateMesh(PedestalHeight, 4.8f, 3.6f);
		Pedestal->SetPosition(XMFLOAT3(21.f, FloorHeight + PedestalHeight * 0.5f, 12.5f));
		Pedestal->GActorObject::SetRotation(frotator(0.f, -18.f, 0.f));
		if (CMaterial* Material = FirstMaterial(*Pedestal))
		{
			Material->SetMaterialType(EMaterialType::HalfLambert);
			Material->SetBaseColor(fvector_4d(0.32f, 0.34f, 0.39f, 1.f));
		}
	}

	if (GSphereMesh* Ceramic = World.CreateActorObject<GSphereMesh>())
	{
		Ceramic->Rename("Ceramic Orb");
		Ceramic->CreateMesh(1.f, 36, 28);
		Ceramic->SetPosition(XMFLOAT3(21.6f, FloorHeight + PedestalHeight + 1.f, 12.2f));
		if (CMaterial* Material = FirstMaterial(*Ceramic))
		{
			Material->SetMaterialType(EMaterialType::PBR);
			Material->SetBaseColor(fvector_4d(0.26f, 0.63f, 0.64f, 1.f));
			Material->SetRoughness(0.42f);
			Material->SetMetallicity(0.05f);
		}
	}

	if (GPyramidMesh* Wedge = World.CreateActorObject<GPyramidMesh>())
	{
		Wedge->Rename("Ochre Wedge");
		Wedge->CreateMesh(EPyramidNumberSides::Pyramid_3, 1, 1);
		Wedge->SetPosition(XMFLOAT3(-8.2f, FloorHeight + 1.f, -1.f));
		Wedge->GActorObject::SetRotation(frotator(0.f, 36.f, 0.f));
		if (CMaterial* Material = FirstMaterial(*Wedge))
		{
			Material->SetMaterialType(EMaterialType::HalfLambert);
			Material->SetBaseColor(fvector_4d(0.78f, 0.43f, 0.18f, 1.f));
		}
	}

	if (GSkinnedMesh* Character = World.CreateActorObject<GSkinnedMesh>())
	{
		const std::string RelativePath = "Animation/LoopCharacter.fbx";
		Character->Rename("Waving Robot");
		if (Character->CreateMesh(FEnginePathHelper::GetEngineContentPath() + "/" + RelativePath))
		{
			Character->SetPosition(XMFLOAT3(-2.5f, FloorHeight, 5.f));
			Character->SetScale(fvector_3d(1.35f));
			Engine_Log("Default scene loaded looping animation: %s", RelativePath.c_str());
		}
		else
		{
			Engine_Log_Warning("Could not place looping animation: %s", RelativePath.c_str());
		}
	}

	if (GSky* InSky = World.CreateActorObject<GSky>())//天空
	{
		InSky->Rename("Sky");
		InSky->SetPosition(XMFLOAT3(0.f, 0.f, 0.f));
	}

	//雾的实例
	if (GFog* Fog = World.CreateActorObject<GFog>())
	{
		Fog->Rename("Height Fog");
		Fog->SetFogColor(fvector_color(0.7f, 0.7f, 0.9f,1.f));
		Fog->SetFogStart(10.f);
		Fog->SetFogRange(500.f);

		Fog->SetFogHeight(5000.f);
		Fog->SetFogTransparentCoefficient(0.00f);

	}
}

namespace
{
	void SetBaselineMaterial(GMesh& Mesh, const fvector_4d& Color, float Roughness, float Metallic = 0.f)
	{
		const auto* Materials = Mesh.GetMaterials();
		if (Materials && !Materials->empty() && Materials->front())
		{
			auto& Material = *Materials->front();
			Material.SetMaterialType(EMaterialType::PBR);
			Material.SetBaseColor(Color);
			Material.SetRoughness(Roughness);
			Material.SetMetallicity(Metallic);
		}
	}

	void AddBaselineDaylight(CWorld& World, float Pitch, float Yaw, float Intensity)
	{
		if (auto* Light = World.CreateActorObject<GParallelLight>())
		{
			Light->Rename("Baseline Key Light");
			// The directional light uses rotation only. Its wireframe editor mesh stays out of view.
			Light->SetPosition(XMFLOAT3(0.f, 75.f, -80.f));
			Light->SetRotation(fvector_3d(Pitch, Yaw, 0.f));
			Light->SetLightIntensity(fvector_3d(Intensity));
		}
		if (auto* Sky = World.CreateActorObject<GSky>())
		{
			Sky->Rename("Baseline Sky");
		}
		// With no fog actor, the existing mesh permutation compiles without fog.
	}

	void AddBaselineBox(CWorld& World, const char* Name, const XMFLOAT3& Center,
		const XMFLOAT3& Size, const fvector_4d& Color)
	{
		if (auto* Box = World.CreateActorObject<GBoxMesh>())
		{
			Box->Rename(Name);
			Box->CreateMesh(Size.y, Size.x, Size.z);
			Box->SetPosition(Center);
			SetBaselineMaterial(*Box, Color, 0.7f);
		}
	}

	void AddBaselineGround(CWorld& World, const XMFLOAT3& Center, float Width, float Depth,
		const fvector_4d& Color, const char* Name = "Baseline Ground")
	{
		if (auto* Ground = World.CreateActorObject<GPlaneMesh>())
		{
			Ground->Rename(Name);
			Ground->CreateMesh(Depth, Width, 2, 2);
			Ground->SetPosition(Center);
			SetBaselineMaterial(*Ground, Color, 0.8f);
		}
	}

	void PopulateBaselineMaterials(CWorld& World)
	{
		AddBaselineDaylight(World, 33.f, 28.f, 1.8f);
		constexpr float Roughness[] = { 0.1f, 0.4f, 0.8f };
		constexpr const char* Names[][3] = {
			{ "Metal 0.10", "Metal 0.40", "Metal 0.80" },
			{ "Dielectric 0.10", "Dielectric 0.40", "Dielectric 0.80" }
		};
		const fvector_4d BaseColor(0.65f, 0.39f, 0.19f, 1.f);
		for (int Row = 0; Row < 2; ++Row)
		{
			for (int Column = 0; Column < 3; ++Column)
			{
				if (auto* Sphere = World.CreateActorObject<GSphereMesh>())
				{
					Sphere->Rename(Names[Row][Column]);
					// Matching subdivisions keep the existing sphere index stride aligned.
					Sphere->CreateMesh(1.45f, 48, 48);
					Sphere->SetPosition(XMFLOAT3((Column - 1) * 3.7f, Row == 0 ? 1.7f : -1.7f, 0.f));
					SetBaselineMaterial(*Sphere, BaseColor, Roughness[Column], Row == 0 ? 1.f : 0.f);
				}
			}
		}
	}

	void PopulateBaselineOutdoor(CWorld& World)
	{
		AddBaselineDaylight(World, 30.f, -63.f, 1.5f);
		const fvector_4d GroundColor(0.43f, 0.41f, 0.37f, 1.f);
		const fvector_4d CasterColor(0.60f, 0.57f, 0.50f, 1.f);
		AddBaselineGround(World, XMFLOAT3(0.f, 0.f, 27.f), 130.f, 140.f, GroundColor);
		AddBaselineBox(World, "Near Shadow Caster", XMFLOAT3(-2.f, 2.f, -3.f),
			XMFLOAT3(3.2f, 4.f, 3.2f), CasterColor);
		AddBaselineBox(World, "Middle Shadow Caster", XMFLOAT3(5.f, 3.f, 19.f),
			XMFLOAT3(3.6f, 6.f, 3.6f), CasterColor);
		AddBaselineBox(World, "Far Shadow Caster", XMFLOAT3(-7.f, 4.5f, 49.f),
			XMFLOAT3(4.4f, 9.f, 4.4f), CasterColor);
	}

	void PopulateBaselineIndoor(CWorld& World, bool bAlternate)
	{
		// Scene geometry and the offline bounce bake share this layout.
#define GY_INDOOR_BOUNDS(MinX, MinY, MinZ, MaxX, MaxY, MaxZ)
#define GY_INDOOR_LIGHT(Pitch, Yaw, Intensity) AddBaselineDaylight(World, Pitch, Yaw, static_cast<float>(Intensity));
#define GY_INDOOR_FLOOR(Name, X, Y, Z, Width, Depth, R, G, B) \
		AddBaselineGround(World, XMFLOAT3{float(X), float(Y), float(Z)}, Width, Depth, fvector_4d(R, G, B, 1.0), Name);
#define GY_INDOOR_BOX(Name, X, Y, Z, DX, DY, DZ, R, G, B) \
		AddBaselineBox(World, Name, XMFLOAT3{float(X), float(Y), float(Z)}, XMFLOAT3{float(DX), float(DY), float(DZ)}, \
			fvector_4d(R, G, B, 1.0));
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
	}
}

void PopulateNewLevelScene(CWorld& World)
{
	AddBaselineDaylight(World, 45.f, -35.f, 1.5f);
	AddBaselineGround(World, XMFLOAT3(0.f, 0.f, 0.f), 30.f, 30.f,
		fvector_4d(0.45f, 0.45f, 0.45f, 1.f), "Level Ground");
	const fvector_3d Eye(0.f, 8.f, -18.f);
	auto* Camera = World.GetCamera();
	Camera->SetPosition(EngineMath::ToFloat3(Eye));
	Camera->FaceTarget(Eye, fvector_3d(0.f, 0.f, 0.f));
	Camera->BuildViewMatrix(0.f);
}

void PopulateLightingBaselineScene(CWorld& World, ELightingBaselineScene Scene,
	DirectX::XMFLOAT3& Eye, DirectX::XMFLOAT3& Target)
{
	switch (Scene)
	{
		case ELightingBaselineScene::Material:
			Eye = XMFLOAT3(0.f, 0.f, -13.f);
			Target = XMFLOAT3(0.f, 0.f, 0.f);
			PopulateBaselineMaterials(World);
			break;
		case ELightingBaselineScene::Outdoor:
			Eye = XMFLOAT3(13.f, 11.f, -22.f);
			Target = XMFLOAT3(1.f, 2.2f, 18.f);
			PopulateBaselineOutdoor(World);
			break;
		case ELightingBaselineScene::Indoor:
			Eye = XMFLOAT3(8.f, 4.7f, -13.f);
			Target = XMFLOAT3(-1.2f, 2.4f, 4.3f);
			PopulateBaselineIndoor(World, false);
			break;
		case ELightingBaselineScene::IndoorAlternate:
			Eye = XMFLOAT3(8.5f, 5.f, -14.3f);
			Target = XMFLOAT3(-0.8f, 2.4f, 4.8f);
			PopulateBaselineIndoor(World, true);
			break;
	}
}
