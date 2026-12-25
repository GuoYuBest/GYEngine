#include "AssetMenuEditor.h"
#include "CodeReflection/ClassManage.h"
#include "CoreObject/ClassObject.h"
#include "../../Core/AssetEditorCommon.h"
#include "../../../Core/EditorCommon.h"
#include "Core/AssetAssistLibrary.h"

#include <filesystem>

void FAssetMenuEditor::RequestCreateDialog()
{
	if (auto SelectedFolder = CurrentSelectAssetPath.lock())
	{
		TargetDirectory = SelectedFolder->FileDirectory;
		AssetName[0] = '\0';
		CreationError.clear();
		ClassFilter.Clear();
		ParentClassIndex = -1;
		bOpenCreateDialog = true;
	}
}

void FAssetMenuEditor::DrawCreateButton()
{
	ImGui::BeginDisabled(CurrentSelectAssetPath.expired());
	if (ImGui::Button("New Blueprint"))
	{
		RequestCreateDialog();
	}
	ImGui::EndDisabled();
}

void FAssetMenuEditor::DrawEditor(float DeltaTime)
{
	if (ImGui::BeginPopupContextWindow("AssetMenu", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
	{
		if (ImGui::MenuItem("New Blueprint", nullptr, false, !CurrentSelectAssetPath.expired()))
		{
			RequestCreateDialog();
		}
		ImGui::EndPopup();
	}

	if (bOpenCreateDialog)
	{
		ImGui::OpenPopup("Create Blueprint");
		bOpenCreateDialog = false;
	}

	if (!ImGui::BeginPopupModal("Create Blueprint", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		return;
	}

	ImGui::TextWrapped("Folder: %s", std::filesystem::path(TargetDirectory).u8string().c_str());
	ImGui::TextUnformatted("Parent Class");
	ClassFilter.Draw("Search##ParentClass");
	if (ImGui::BeginListBox("##ParentClasses", ImVec2(-FLT_MIN, 6 * ImGui::GetTextLineHeightWithSpacing())))
	{
		for (int Index = 0; Index < FClassManage::GetNum(); ++Index)
		{
			const FClassID* Class = FClassManage::Get(Index);
			if (!Class || !Class->ClassObject || !Class->ClassObject->RegisterClassObjectDelegate.IsBound() ||
				!ClassFilter.PassFilter(Class->ClassName))
			{
				continue;
			}

			ImGui::PushID(Index);
			if (ImGui::Selectable(Class->ClassName, ParentClassIndex == Index))
			{
				ParentClassIndex = Index;
				CreationError.clear();
			}
			ImGui::PopID();
		}

		ImGui::EndListBox();
	}

	if (ImGui::InputText("Asset Name", AssetName, IM_ARRAYSIZE(AssetName)))
	{
		CreationError.clear();
	}
	ImGui::TextUnformatted("1-64 letters, digits, underscores, or hyphens");
	if (!CreationError.empty())
	{
		ImGui::TextWrapped("%s", CreationError.c_str());
	}

	ImGui::BeginDisabled(ParentClassIndex < 0 || AssetName[0] == '\0');
	if (ImGui::Button("Create"))
	{
		if (AssetAssistLibrary::CreateAndSaveBlueprint(TargetDirectory, AssetName, ParentClassIndex, CreationError))
		{
			BlueprintEditorSelected::Add(EBlueprintSelectedType::BlueprintSelected_Object, AssetName);
			ImGui::CloseCurrentPopup();
		}
	}
	ImGui::EndDisabled();

	ImGui::SameLine();
	if (ImGui::Button("Cancel"))
	{
		ImGui::CloseCurrentPopup();
	}

	ImGui::EndPopup();
}
