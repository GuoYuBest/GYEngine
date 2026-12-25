#include "ObjectAssetMenuEditor.h"
#include "../../../Core/EditorCommon.h"
#include "Core/AssetAssistLibrary.h"

#include <algorithm>
#include <filesystem>

void FObjectAssetMenuEditor::DrawAssetActions(const char* AssetPath)
{
	if (ImGui::BeginPopupContextItem())
	{
		if (ImGui::MenuItem("Delete Asset"))
		{
			PendingAssetPath = AssetPath;
			OperationError.clear();
			bOpenDeleteDialog = true;
		}
		ImGui::EndPopup();
	}
}

void FObjectAssetMenuEditor::DrawEditor(float DeltaTime)
{
	if (bOpenDeleteDialog)
	{
		ImGui::OpenPopup("Delete Blueprint Asset");
		bOpenDeleteDialog = false;
	}

	if (!ImGui::BeginPopupModal("Delete Blueprint Asset", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		return;
	}

	const float WrapWidth = (std::min)(440.0f * ImGui::GetIO().FontGlobalScale,
		ImGui::GetMainViewport()->WorkSize.x * 0.8f);
	ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + WrapWidth);
	ImGui::TextUnformatted("Delete this blueprint asset?");
	ImGui::TextUnformatted(std::filesystem::path(PendingAssetPath).u8string().c_str());
	ImGui::TextUnformatted("Its window will close and discard any unsaved edits.");

	if (!OperationError.empty())
	{
		ImGui::TextUnformatted(OperationError.c_str());
	}
	ImGui::PopTextWrapPos();

	if (ImGui::Button("Delete"))
	{
		std::string ClosedAssetName;
		if (AssetAssistLibrary::DeleteBlueprint(PendingAssetPath, ClosedAssetName, OperationError))
		{
			if (!ClosedAssetName.empty())
			{
				BlueprintEditorSelected::Close(ClosedAssetName);
			}
			ImGui::CloseCurrentPopup();
		}
	}

	ImGui::SameLine();
	if (ImGui::Button("Cancel"))
	{
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

void FObjectAssetMenuEditor::ShutdownEditor()
{
	PendingAssetPath.clear();
	OperationError.clear();
	bOpenDeleteDialog = false;
}
