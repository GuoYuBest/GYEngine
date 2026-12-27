#include "AdvancedLightingScene.h"
#include "World.h"
#include "../Actor/Light/ParallelLight.h"
#include "../Actor/Light/PointLight.h"
#include "../Actor/Light/RectLight.h"
#include "../Actor/Sky/Sky.h"
#include "../Mesh/BoxMesh.h"
#include "../Mesh/Core/Material/Material.h"
#include "../Mesh/PlaneMesh.h"
#include "../Mesh/SphereMesh.h"

namespace
{
	void SetSampleMaterial(GMesh& Mesh, EMaterialType Model, const fvector_4d& Color, float Roughness,
		float Metallic = 0.f, float Thickness = 0.f)
	{
		const auto* Materials = Mesh.GetMaterials();
		if (Materials && !Materials->empty() && Materials->front())
		{
			CMaterial& Material = *Materials->front();
			Material.SetMaterialType(Model);
			Material.SetBaseColor(Color);
			Material.SetRoughness(Roughness);
			Material.SetMetallicity(Metallic);
			Material.SetFloatParam(0, Thickness);
		}
	}

	void AddSampleBox(CWorld& World, const char* Name, const XMFLOAT3& Position, const XMFLOAT3& Dimensions,
		const fvector_4d& Color)
	{
		if (auto* Box = World.CreateActorObject<GBoxMesh>())
		{
			Box->Rename(Name);
			Box->CreateMesh(Dimensions.y, Dimensions.x, Dimensions.z);
			Box->SetPosition(Position);
			SetSampleMaterial(*Box, EMaterialType::PBR, Color, 0.76f);
		}
	}

	void AddSampleSphere(CWorld& World, const char* Name, const XMFLOAT3& Position, EMaterialType Model,
		const fvector_4d& Color, float Roughness, float Metallic, float Thickness = 0.f)
	{
		if (auto* Sphere = World.CreateActorObject<GSphereMesh>())
		{
			Sphere->Rename(Name);
			Sphere->CreateMesh(1.15f, 48, 48);
			Sphere->SetPosition(Position);
			SetSampleMaterial(*Sphere, Model, Color, Roughness, Metallic, Thickness);
		}
	}
}

void PopulateAdvancedLightingScene(CWorld& World, XMFLOAT3& Eye, XMFLOAT3& Target, bool bEnableAreaLight)
{
	Eye = XMFLOAT3(0.f, 4.2f, -12.f);
	Target = XMFLOAT3(0.f, 2.0f, 2.5f);
	if (auto* Sky = World.CreateActorObject<GSky>())
	{
		Sky->Rename("Lighting Studio Sky");
	}

	if (auto* Area = World.CreateActorObject<GRectLight>())
	{
		Area->Rename("Wide Studio Softbox");
		Area->SetPosition(XMFLOAT3(-3.5f, 5.2f, -3.0f));
		Area->SetRotation(fvector_3d(36.f, 28.f, 15.f));
		Area->SetDimensions(5.f, 2.2f);
		Area->SetEndAttenuation(25.f);
		Area->SetLightIntensity(bEnableAreaLight ? fvector_3d(8.f, 6.8f, 5.4f) : fvector_3d(0.f));
	}

	if (auto* Rim = World.CreateActorObject<GParallelLight>())
	{
		Rim->Rename("Directional Backlight");
		Rim->SetPosition(XMFLOAT3(0.f, 75.f, 80.f));
		Rim->SetRotation(fvector_3d(26.f, 157.f, 0.f));
		Rim->SetLightIntensity(fvector_3d(0.9f, 1.1f, 1.5f));
	}
	if (auto* Point = World.CreateActorObject<GPointLight>())
	{
		Point->Rename("Point Shadow Reference");
		Point->SetAnimatePosition(false);
		Point->SetPosition(XMFLOAT3(1.6f, 3.5f, -0.8f));
		Point->SetStartAttenuation(1.5f);
		Point->SetEndAttenuation(12.f);
		Point->SetLightIntensity(fvector_3d(1.3f, 0.8f, 1.1f));
	}

	if (auto* Ground = World.CreateActorObject<GPlaneMesh>())
	{
		Ground->Rename("Lighting Studio Floor");
		Ground->CreateMesh(27.f, 22.f, 2, 2);
		Ground->SetPosition(XMFLOAT3(0.f, 0.f, 1.f));
		SetSampleMaterial(*Ground, EMaterialType::PBR, fvector_4d(0.29f, 0.33f, 0.40f, 1.f), 0.26f, 0.24f);
	}

	AddSampleBox(World, "Backdrop", XMFLOAT3(0.f, 3.2f, 8.5f), XMFLOAT3(15.f, 6.4f, 0.35f),
		fvector_4d(0.22f, 0.26f, 0.34f, 1.f));
	AddSampleBox(World, "Backlight Occluder", XMFLOAT3(3.0f, 2.35f, 5.3f), XMFLOAT3(0.50f, 4.7f, 0.55f),
		fvector_4d(0.22f, 0.26f, 0.34f, 1.f));
	AddSampleSphere(World, "Rough Metal Area-Light Reference", XMFLOAT3(-3.8f, 1.16f, 1.1f),
		EMaterialType::PBR, fvector_4d(0.67f, 0.69f, 0.74f, 1.f), 0.27f, 0.83f);
	AddSampleSphere(World, "Skin Diffusion and Transmission", XMFLOAT3(-0.85f, 1.16f, 1.1f),
		EMaterialType::SubsurfaceSkin, fvector_4d(0.70f, 0.24f, 0.15f, 1.f), 0.43f, 0.f, 0.37f);
	AddSampleSphere(World, "Kajiya-Kay Hair Highlight", XMFLOAT3(2.1f, 1.16f, 1.1f),
		EMaterialType::AnisotropyKajiyaKay, fvector_4d(0.19f, 0.067f, 0.028f, 1.f), 0.32f, 0.f);
}
