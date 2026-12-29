#include "OutsideDetailsEditor.h"
#include "../BrowseEditor/Core/AssetFileDirectory.h"
#include "../Core/EditorCommon.h"
#include "../MaterialEditor/MaterialEditor.h"
#include "../EditorEngine.h"
#include "../../Common/OperationHandleSelectManage.h"
#include "../../Engine/Actor/CameraActor.h"
#include "../../Engine/Actor/Light/RectLight.h"
#include "../../Engine/Actor/Light/SpotLight.h"
#include "../../Engine/Actor/Pawn.h"
#include "../../Engine/Actor/TriggerVolume.h"
#include "../../Engine/Component/Light/RectLightComponent.h"
#include "../../Engine/Core/World.h"
#include "../../Engine/Mesh/Core/Mesh.h"
#include "../../Engine/Mesh/Core/Material/Material.h"
#include "../../Engine/Platform/Windows/WindowsEngine.h"
#include "Core/MaterialAsset.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string_view>
#include <utility>

namespace
{
	// Match the finite numeric limit accepted by Level files.
	constexpr float MaximumLightValue = 1.e8f;
	constexpr float MaximumConeAngle = 89.f;

	bool DrawFloatValue(const char* Label, float& Value, float Step, float Minimum, float Maximum,
		const char* Format = "%.6g")
	{
		float EditedValue = Value;
		if (!ImGui::DragFloat(Label, &EditedValue, Step, Minimum, Maximum, Format, ImGuiSliderFlags_AlwaysClamp) ||
			!std::isfinite(EditedValue))
		{
			return false;
		}
		Value = std::clamp(EditedValue, Minimum, Maximum);
		return true;
	}

	void DrawBoxValue(const char* Label, XMFLOAT3& Value, float Minimum)
	{
		float Edited[] = { Value.x, Value.y, Value.z };
		constexpr float Maximum = 1.e8f;
		if (ImGui::DragFloat3(Label, Edited, .05f, Minimum, Maximum, "%.6g", ImGuiSliderFlags_AlwaysClamp) &&
			std::isfinite(Edited[0]) && std::isfinite(Edited[1]) && std::isfinite(Edited[2]))
		{
			Value = { std::clamp(Edited[0], Minimum, Maximum), std::clamp(Edited[1], Minimum, Maximum),
				std::clamp(Edited[2], Minimum, Maximum) };
		}
	}

	void DrawBoxCollisionDetails(CBoxCollisionComponent& Collision, bool bTrigger, bool bRunner)
	{
		if (!ImGui::CollapsingHeader("Box Collision", ImGuiTreeNodeFlags_DefaultOpen))
		{
			return;
		}
		if (bTrigger)
		{
			ImGui::TextUnformatted("Mode: Overlap");
		}
		else
		{
			const bool bBlocks = Collision.Mode == EBoxCollisionMode::Block;
			if (ImGui::Button(bBlocks ? "Remove Blocking Collision" : "Add Blocking Collision"))
			{
				Collision.Mode = bBlocks ? EBoxCollisionMode::Disabled : EBoxCollisionMode::Block;
			}
		}
		if (bRunner && Collision.Mode == EBoxCollisionMode::Disabled)
		{
			ImGui::TextDisabled("Runner still uses this box for movement and triggers.");
		}
		if (Collision.Mode != EBoxCollisionMode::Disabled || bRunner)
		{
			DrawBoxValue("Half Extents", Collision.HalfExtents, .001f);
			DrawBoxValue("Center Offset", Collision.Offset, -1.e8f);
			ImGui::TextDisabled("Axis-aligned. Extents and offset follow actor scale.");
		}
	}

	void DrawRunnerDetails(CRunnerMovementComponent& Runner)
	{
		if (!ImGui::CollapsingHeader("Runner Movement", ImGuiTreeNodeFlags_DefaultOpen))
		{
			return;
		}
		if (ImGui::Button(Runner.bEnabled ? "Remove Movement Component" : "Add Movement Component"))
		{
			Runner.bEnabled = !Runner.bEnabled;
		}
		if (Runner.bEnabled)
		{
			int Mode = Runner.bUseMoveInput ? 0 : 1;
			if (ImGui::Combo("Movement Mode", &Mode, "Character\0Auto-run\0"))
			{
				Runner.bUseMoveInput = Mode == 0;
			}
			constexpr float Maximum = 1.e8f;
			DrawFloatValue("Run Speed", Runner.RunSpeed, .1f, 0.f, Maximum);
			DrawFloatValue("Jump Speed", Runner.JumpSpeed, .1f, .001f, Maximum);
			DrawFloatValue("Gravity", Runner.Gravity, .1f, .001f, Maximum);
		}
	}

	void DrawLightDetails(GLight& Light)
	{
		auto* Component = const_cast<CLightComponent*>(Light.GetLightComponent());
		if (!Component || !ImGui::CollapsingHeader("Lighting", ImGuiTreeNodeFlags_DefaultOpen))
		{
			return;
		}

		const auto& Current = Component->GetLightIntensity();
		float Intensity[] = { Current.x, Current.y, Current.z };
		if (ImGui::DragFloat3("Light Intensity (RGB)", Intensity, .05f, 0.f, MaximumLightValue, "%.6g",
			ImGuiSliderFlags_AlwaysClamp) && std::isfinite(Intensity[0]) && std::isfinite(Intensity[1]) &&
			std::isfinite(Intensity[2]))
		{
			Light.SetLightIntensity(fvector_3d(std::clamp(Intensity[0], 0.f, MaximumLightValue),
				std::clamp(Intensity[1], 0.f, MaximumLightValue), std::clamp(Intensity[2], 0.f, MaximumLightValue)));
		}

		auto* Range = dynamic_cast<GRangeLight*>(&Light);
		if (!Range)
		{
			return;
		}
		auto* Rect = dynamic_cast<GRectLight*>(&Light);
		float Distance = Range->GetEndAttenuation();
		if (DrawFloatValue("Range", Distance, .1f, 0.f, MaximumLightValue))
		{
			Range->SetEndAttenuation(Distance);
			if (!Rect)
			{
				const float Start = Range->GetStartAttenuation();
				const float ClampedStart = std::isfinite(Start) ? std::clamp(Start, 0.f, Distance) : 0.f;
				if (ClampedStart != Start)
				{
					Range->SetStartAttenuation(ClampedStart);
				}
			}
		}
		if (!Rect)
		{
			float FalloffStart = Range->GetStartAttenuation();
			const float Limit = std::isfinite(Distance) ? std::clamp(Distance, 0.f, MaximumLightValue) : 0.f;
			if (DrawFloatValue("Falloff Start", FalloffStart, .1f, 0.f, Limit))
			{
				Range->SetStartAttenuation(FalloffStart);
			}
		}

		if (auto* Spot = dynamic_cast<GSpotLight*>(&Light))
		{
			float Inner = Spot->GetConicalInnerCorner();
			float Outer = Spot->GetConicalOuterCorner();
			const float InnerLimit = std::isfinite(Outer) ? std::clamp(Outer, 0.f, MaximumConeAngle) : MaximumConeAngle;
			if (DrawFloatValue("Inner Cone Angle", Inner, .25f, 0.f, InnerLimit, "%.2f deg"))
			{
				Spot->SetConicalInnerCorner(Inner);
			}
			const float CurrentInner = Spot->GetConicalInnerCorner();
			const float OuterLimit = std::isfinite(CurrentInner) ? std::clamp(CurrentInner, 0.f, MaximumConeAngle) : 0.f;
			if (DrawFloatValue("Outer Cone Angle", Outer, .25f, OuterLimit, MaximumConeAngle, "%.2f deg"))
			{
				Spot->SetConicalOuterCorner(Outer);
			}
		}
		else if (Rect)
		{
			const auto* RectComponent = static_cast<const CRectLightComponent*>(Component);
			float Width = 2.f * RectComponent->GetHalfWidth();
			float Height = 2.f * RectComponent->GetHalfHeight();
			const bool bWidthChanged = DrawFloatValue("Width", Width, .1f, .01f, 1000.f);
			const bool bHeightChanged = DrawFloatValue("Height", Height, .1f, .01f, 1000.f);
			if (bWidthChanged || bHeightChanged)
			{
				Rect->SetDimensions(Width, Height);
			}
		}
	}

	template<class FAssetFilter>
	void CollectContentAssets(const FFileDirectory& Directory, const std::filesystem::path& Content,
		std::vector<std::filesystem::path>& Assets, const FAssetFilter& Matches)
	{
		for (const auto& Asset : Directory.Assets)
		{
			if (Matches(Asset.Type))
			{
				Assets.push_back(Asset.GetFilePath().lexically_relative(Content));
			}
		}
		for (const auto& Child : Directory.Directorys)
		{
			CollectContentAssets(*Child, Content, Assets, Matches);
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
				const auto ActorId = Actor->GetGuidString();
				if (MaterialActorId != ActorId)
				{
					MaterialActorId = ActorId;
					MaterialError.clear();
				}
				ImGui::PushID(ActorId.c_str());
				bool bVisible = Actor->IsVisible();
				if (ImGui::Checkbox("Visible", &bVisible))
				{
					Actor->SetVisible(bVisible);
				}
				if (auto* Pawn = dynamic_cast<GPawn*>(Actor))
				{
					bool bStartup = Pawn->IsAutoPossessed();
					if (ImGui::Checkbox("Control on Start", &bStartup))
					{
						World->SetStartupActor(Pawn, bStartup);
					}
					DrawRunnerDetails(Pawn->GetRunnerMovement());
					DrawBoxCollisionDetails(Pawn->GetBoxCollision(), false, Pawn->GetRunnerMovement().bEnabled);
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
					if (ImGui::CollapsingHeader("Camera Follow", ImGuiTreeNodeFlags_DefaultOpen))
					{
						auto& Follow = Camera->GetFollowSettings();
						ImGui::Checkbox("Follow Controlled Pawn", &Follow.bEnabled);
						if (Follow.bEnabled)
						{
							DrawBoxValue("World Offset", Follow.Offset, -1.e8f);
							DrawFloatValue("Smoothing", Follow.Smoothing, .1f, 0.f, FGameplayCameraFollowSettings::MaximumSmoothing);
						}
					}
				}
				else if (auto* Light = dynamic_cast<GLight*>(Actor))
				{
					DrawLightDetails(*Light);
				}
				else if (CLevel::CanReplaceStaticMesh(*Actor))
				{
					DrawStaticMeshDetails(*Actor);
					DrawBoxCollisionDetails(Actor->GetBoxCollision(), false, false);
				}
				else if (auto* Trigger = dynamic_cast<GTriggerVolume*>(Actor))
				{
					DrawBoxCollisionDetails(Trigger->GetBoxCollision(), true, false);
				}
				if (auto* Mesh = dynamic_cast<GMesh*>(Actor); Mesh && CanApplyMaterialAssetToMesh(*Mesh))
				{
					DrawMeshMaterials(*Mesh);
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
			CollectContentAssets(*Directory, Content, StaticMeshAssets, [](ImportedAsset::EType Type)
			{
				return Type == ImportedAsset::EType::Obj || Type == ImportedAsset::EType::Fbx;
			});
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

void FOutsideDetailsEditor::DrawMeshMaterials(GMesh& Mesh)
{
	if (!ImGui::CollapsingHeader("Materials", ImGuiTreeNodeFlags_DefaultOpen))
	{
		return;
	}

	const auto& Slots = *Mesh.GetMaterials();
	if (Slots.empty())
	{
		ImGui::TextDisabled("This mesh has no material slots.");
	}
	for (size_t SlotIndex = 0; SlotIndex < Slots.size(); ++SlotIndex)
	{
		const auto* Material = Slots[SlotIndex];
		ImGui::Text("Slot %zu", SlotIndex);
		if (!Material)
		{
			ImGui::TextDisabled("Unavailable");
			continue;
		}

		const auto& Source = Material->GetSourceAssetPath();
		ImGui::PushID(static_cast<int>(SlotIndex));
		ImGui::SetNextItemWidth(-FLT_MIN);
		if (ImGui::BeginCombo("##MaterialAsset", Source.empty() ? "Mesh Material" : Source.c_str(),
			ImGuiComboFlags_HeightLarge))
		{
			const auto ContentPath = FEnginePathHelper::GetEngineContentPath();
			const std::filesystem::path Content(ContentPath);
			if (ImGui::IsWindowAppearing())
			{
				MaterialAssets.clear();
				if (const auto Directory = FFileDirectory::Scan(ContentPath))
				{
					CollectContentAssets(*Directory, Content, MaterialAssets, [](ImportedAsset::EType Type)
					{
						return Type == ImportedAsset::EType::Material;
					});
					std::sort(MaterialAssets.begin(), MaterialAssets.end());
				}
			}
			if (MaterialAssets.empty())
			{
				ImGui::TextDisabled("Use New Material in Browse Editor to create a material.");
			}
			for (const auto& AssetPath : MaterialAssets)
			{
				const auto Label = AssetPath.generic_u8string();
				const bool bSelected = Label == Source;
				if (ImGui::Selectable(Label.c_str(), bSelected))
				{
					const auto AbsolutePath = Content / AssetPath;
					FMaterialAssetData Data;
					std::string Error;
					if (!MaterialEditor::LoadForAssignment(AbsolutePath, Data, Error) ||
						!ApplyMaterialAssetToMesh(Mesh, SlotIndex, Data, AbsolutePath, Error))
					{
						MaterialError = "Slot " + std::to_string(SlotIndex) + ": " + Error;
					}
					else
					{
						MaterialError.clear();
					}
				}
				if (bSelected)
				{
					ImGui::SetItemDefaultFocus();
				}
			}
			ImGui::EndCombo();
		}
		ImGui::PopID();
	}
	if (!MaterialError.empty())
	{
		ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 175, 140, 255));
		ImGui::TextWrapped("%s", MaterialError.c_str());
		ImGui::PopStyleColor();
	}
}

void FOutsideDetailsEditor::ShutdownEditor()
{
}
