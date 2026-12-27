#include "DefaultScene.h"
#include "World.h"
#include "Core/Path/EnginePath.h"
#include "../Actor/Light/ParallelLight.h"
#include "../Actor/Sky/Fog.h"
#include "../Actor/Sky/Sky.h"
#include "../Component/Mesh/Core/MeshComponentType.h"
#include "../Debug/Log/SimpleLog.h"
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
