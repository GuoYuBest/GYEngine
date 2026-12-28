#include "OutsideDetailsEditor.h"
#include "../BrowseEditor/Core/AssetFileDirectory.h"
#include "../EditorEngine.h"
#include "../../Common/OperationHandleSelectManage.h"
#include "../../Engine/Actor/CameraActor.h"
#include "../../Engine/Actor/Light/Core/Light.h"
#include "../../Engine/Actor/Pawn.h"
#include "../../Engine/Component/Light/Core/LightComponent.h"
#include "../../Engine/Core/World.h"
#include "../../Engine/Mesh/Core/Mesh.h"
#include "../../Engine/Platform/Windows/WindowsEngine.h"

#include <cmath>
#include <string_view>
#include <utility>

namespace
{
	void CollectStaticMeshAssets(const FFileDirectory& Directory, const std::filesystem::path& Content,
		std::vector<std::filesystem::path>& Assets)
	{
		for (const auto& Asset : Directory.Assets)
		{
			if (Asset.Type == ImportedAsset::EType::Obj || Asset.Type == ImportedAsset::EType::Fbx)
			{
				Assets.push_back(Asset.GetFilePath().lexically_relative(Content));
			}
		}
		for (const auto& Child : Directory.Directorys)
		{
			CollectStaticMeshAssets(*Child, Content, Assets);
		}
	}
}

FOutsideDetailsEditor::FOutsideDetailsEditor(bool& InOpen)
	: bOpen(InOpen)
{
}

void FOutsideDetailsEditor::InitializeEditor()
{
	Super::InitializeEditor();
}

void FOutsideDetailsEditor::DrawEditor(float DeltaTime)
{
	if (bOpen)
	{
		ImGui::SetNextWindowSize(ImVec2(500, 400), ImGuiCond_FirstUseEver);

		if (ImGui::Begin("DetailsEditor", &bOpen) && bOpen)
		{
			auto* Actor = FOperationHandleSelectManage::Get()->GetSelectedActor();
			UpdateActorDetailsEditor(Actor);
			if (auto* World = IDirectXDeviceInterfece{}.GetWorld(); World && Actor)
			{
				ImGui::PushID(Actor->GetGuidString().c_str());
				if (auto* Pawn = dynamic_cast<GPawn*>(Actor))
				{
					bool bStartup = Pawn->IsAutoPossessed();
					if (ImGui::Checkbox("Control on Start", &bStartup))
					{
						World->SetStartupActor(Pawn, bStartup);
					}
				}
				else if (auto* Camera = dynamic_cast<GCameraActor*>(Actor))
				{
					bool bStartup = Camera->IsStartupCamera();
					if (ImGui::Checkbox("Use on Start", &bStartup))
					{
						World->SetStartupActor(Camera, bStartup);
					}
					float FieldOfView = Camera->GetFieldOfViewDegrees();
					if (ImGui::SliderFloat("Vertical Field of View", &FieldOfView,
						GCameraActor::MinimumFieldOfViewDegrees, GCameraActor::MaximumFieldOfViewDegrees, "%.0f deg"))
					{
						Camera->SetFieldOfViewDegrees(FieldOfView);
					}
				}
				else if (CLevel::CanReplaceStaticMesh(*Actor))
				{
					DrawStaticMeshDetails(*Actor);
				}
				ImGui::PopID();
			}
			if (auto* Light = dynamic_cast<GLight*>(Actor); Light && Light->GetLightComponent())
			{
				const auto& Current = const_cast<CLightComponent*>(Light->GetLightComponent())->GetLightIntensity();
				float Intensity[] = { Current.x, Current.y, Current.z };
				ImGui::PushID(Light->GetGuidString().c_str());
				if (ImGui::InputFloat3("Light Intensity (RGB)", Intensity, "%.6g") &&
					std::isfinite(Intensity[0]) && std::isfinite(Intensity[1]) && std::isfinite(Intensity[2]))
				{
					Light->SetLightIntensity(fvector_3d(std::fmax(Intensity[0], 0.f),
						std::fmax(Intensity[1], 0.f), std::fmax(Intensity[2], 0.f)));
				}
				ImGui::PopID();
			}
		}
		ImGui::End();
	}
}

void FOutsideDetailsEditor::DrawStaticMeshDetails(GActorObject& Actor)
{
	const auto* Mesh = static_cast<GMesh*>(&Actor);
	const auto& Source = Mesh->GetMeshSource();
	const std::filesystem::path SourcePath(Source.AssetPath);
	const char* CurrentPrimitive = CLevel::GetStaticMeshPrimitiveLabel(Actor);
	const auto Label = CurrentPrimitive ? std::string(CurrentPrimitive) : SourcePath.filename().u8string();
	ImGui::TextUnformatted("Static Mesh");
	if (!ImGui::BeginCombo("##StaticMesh", Label.c_str(), ImGuiComboFlags_HeightLarge))
	{
		return;
	}

	const auto QueueMeshReplacement = [&](const auto& MeshChoice)
	{
		std::string Error;
		auto* Engine = IDirectXDeviceInterfece{}.GetEngine();
		if (Engine && !Engine->QueueStaticMeshReplacement(&Actor, MeshChoice, Error))
		{
			IDirectXDeviceInterfece{}.GetEditorEngine()->ReportLevelSwitchError(std::move(Error));
		}
	};
	ImGui::TextDisabled("Built-in");
	for (const auto Type : CLevel::StaticMeshPrimitives)
	{
		const char* PrimitiveLabel = CLevel::GetStaticMeshPrimitiveLabel(Type);
		const bool bSelected = CurrentPrimitive && std::string_view(CurrentPrimitive) == PrimitiveLabel;
		if (ImGui::Selectable(PrimitiveLabel, bSelected) && !bSelected)
		{
			QueueMeshReplacement(Type);
		}
		if (bSelected)
		{
			ImGui::SetItemDefaultFocus();
		}
	}

	const std::filesystem::path Content(FEnginePathHelper::GetEngineContentPath());
	if (ImGui::IsWindowAppearing())
	{
		StaticMeshAssets.clear();
		if (const auto Directory = FFileDirectory::Scan(FEnginePathHelper::GetEngineContentPath()))
		{
			CollectStaticMeshAssets(*Directory, Content, StaticMeshAssets);
		}
	}

	ImGui::Separator();
	ImGui::TextDisabled("Content");
	if (StaticMeshAssets.empty())
	{
		ImGui::TextDisabled("Import an OBJ or FBX in Browse Editor to add meshes.");
	}
	const auto CurrentAsset = (Content / SourcePath).lexically_normal();
	for (const auto& AssetPath : StaticMeshAssets)
	{
		const auto AbsoluteAsset = (Content / AssetPath).lexically_normal();
		const auto AssetLabel = AssetPath.generic_u8string();
		const bool bSelected = !SourcePath.empty() && _wcsicmp(CurrentAsset.c_str(), AbsoluteAsset.c_str()) == 0;
		if (ImGui::Selectable(AssetLabel.c_str(), bSelected) && !bSelected)
		{
			QueueMeshReplacement(AbsoluteAsset);
		}
		if (bSelected)
		{
			ImGui::SetItemDefaultFocus();
		}
	}
	ImGui::EndCombo();
}

void FOutsideDetailsEditor::ShutdownEditor()
{
}
