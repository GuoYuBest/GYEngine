#include "ToolbarEditor.h"
#include "../EditorEngine.h"
#include "../MaterialEditor/MaterialEditor.h"
#include "../Core/IndoorBakeAuthoring.h"
#include "../Common/OperationHandleSelectManage.h"
#include "../../Engine/Interface/DirectXDeviceInterfece.h"
#include "../../Engine/Actor/Light/RectLight.h"
#include "../../Engine/Core/Camera.h"
#include "../../Engine/Core/World.h"
#include "../../Engine/Mesh/Core/Mesh.h"
#include "../../Engine/Mesh/Core/Material/Material.h"
#include "../../Engine/Config/EngineRenderConfig.h"
#include "../../Engine/Debug/Log/SimpleLog.h"

#include <shellapi.h>
#include <string>

namespace
{
	CMaterial* GetSelectedMaterial()
	{
		auto* Actor = dynamic_cast<GMesh*>(FOperationHandleSelectManage::Get()->GetSelectedActor());
		auto* Materials = Actor ? Actor->GetMaterials() : nullptr;
		return Materials && !Materials->empty() ? Materials->front() : nullptr;
	}

	void OpenTestScene(const wchar_t* Preset)
	{
		std::wstring Executable(32768, L'\0');
		const DWORD Length = GetModuleFileNameW(nullptr, Executable.data(), static_cast<DWORD>(Executable.size()));
		if (!Length || Length == Executable.size())
		{
			Engine_Log_Error("Could not find the GYEngine executable to open the test scene.");
			return;
		}
		Executable.resize(Length);
		const std::wstring Arguments = std::wstring(L"--test-scene ") + Preset;
		const auto Result = reinterpret_cast<INT_PTR>(
			ShellExecuteW(nullptr, L"open", Executable.c_str(), Arguments.c_str(), nullptr, SW_SHOWNORMAL));
		if (Result <= 32)
		{
			Engine_Log_Error("Could not open the lighting test scene (shell error %d).", static_cast<int>(Result));
		}
	}
}

void FToolbarEditor::InitializeEditor()
{

}

void FToolbarEditor::DrawEditor(float DeltaTime)
{
	if (ImGui::BeginMainMenuBar())
	{
		if (ImGui::BeginMenu("Windows"))
		{
			ImGui::MenuItem("OutLine", nullptr, &WindowVisibility.bOutLine);
			ImGui::MenuItem("DetailsEditor", nullptr, &WindowVisibility.bDetails);
			ImGui::MenuItem("Browse Editor", nullptr, &WindowVisibility.bBrowse);
			ImGui::MenuItem("Log", nullptr, &WindowVisibility.bLog);
			ImGui::MenuItem("Performance Details", nullptr, &WindowVisibility.bPerformanceDetails);
			if (ImGui::MenuItem("Material Editor"))
			{
				MaterialEditor::ShowEditor();
			}
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Scenes"))
		{
			if (ImGui::MenuItem("Material Test"))
			{
				OpenTestScene(L"material");
			}
			if (ImGui::MenuItem("Outdoor Shadow Test"))
			{
				OpenTestScene(L"outdoor");
			}
			if (ImGui::MenuItem("Indoor Corner Test"))
			{
				OpenTestScene(L"indoor");
			}
			if (ImGui::MenuItem("Alternate Indoor Test"))
			{
				OpenTestScene(L"indoor-alt");
			}
			if (ImGui::MenuItem("Advanced Lighting Test"))
			{
				OpenTestScene(L"advanced");
			}
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Lighting"))
		{
			FEngineRenderConfig* Config = FEngineRenderConfig::GetRenderConfig();
			ImGui::MenuItem("Screen-Space Ambient Occlusion", nullptr, &Config->bEnableSSAO);
			if (Config->bIndoorLightingScene)
			{
				ImGui::MenuItem("Indoor Diffuse Bounce", nullptr, &Config->bEnableIndoorBounce);
			}
			if (ImGui::MenuItem("Indoor Bake..."))
			{
				FIndoorBakeAuthoring::Open();
			}
			if (ImGui::BeginMenu("Environment and Reflections"))
			{
				static char Key[256] = {};
				ImGui::InputText("Sky cube key", Key, sizeof(Key));
				if (ImGui::Button("Use sky"))
				{
					Config->SkyTextureKey = Key;
				}
				ImGui::SameLine();
				if (ImGui::Button("Use scene sky"))
				{
					Config->SkyTextureKey.clear();
				}
				ImGui::MenuItem("Local Reflection Probes", nullptr, &Config->bEnableLocalReflectionProbes);
				ImGui::MenuItem("Screen-Space Reflections", nullptr, &Config->bEnableScreenSpaceReflections);
				ImGui::EndMenu();
			}
			ImGui::MenuItem("Cascaded Directional Shadows", nullptr, &Config->bEnableCascadedShadows);
			ImGui::MenuItem("Planar Soft Shadows", nullptr, &Config->bEnableSoftShadows);
			ImGui::MenuItem("Point Shadow Filtering", nullptr, &Config->bEnablePointShadowFiltering);
			ImGui::MenuItem("Volumetric Lighting", nullptr, &Config->bEnableVolumetricLighting);
			ImGui::MenuItem("Screen-Space Diffuse Bounce", nullptr, &Config->bEnableScreenSpaceIndirectLighting);
			if (auto* World = IDirectXDeviceInterfece{}.GetWorld(); World && World->GetCamera() &&
				ImGui::MenuItem("Add Rectangle Light"))
			{
				auto* Camera = World->GetCamera();
				auto* Light = World->CreateActorObject<GRectLight>();
				if (Light)
				{
					const XMFLOAT3 Position = Camera->GetPosition();
					const XMFLOAT3 Forward = Camera->GetForwardVector();
					Light->SetPosition(XMFLOAT3(Position.x + 4.f * Forward.x,
						Position.y + 4.f * Forward.y, Position.z + 4.f * Forward.z));
					Light->SetLightIntensity(fvector_3d(3.f, 3.f, 3.f));
				}
			}
			if (auto* Material = GetSelectedMaterial(); ImGui::BeginMenu("Selected Material", Material != nullptr))
			{
				if (ImGui::MenuItem("PBR Surface")) Material->SetMaterialType(EMaterialType::PBR);
				if (ImGui::MenuItem("Skin Diffusion")) Material->SetMaterialType(EMaterialType::SubsurfaceSkin);
				if (ImGui::MenuItem("Kajiya-Kay Hair")) Material->SetMaterialType(EMaterialType::AnisotropyKajiyaKay);
				ImGui::EndMenu();
			}
			ImGui::EndMenu();
		}

		ImGui::EndMainMenuBar();
	}
	if (auto* World = IDirectXDeviceInterfece{}.GetWorld())
	{
		FIndoorBakeAuthoring::Draw(*World);
	}
}

void FToolbarEditor::ShutdownEditor()
{

}
