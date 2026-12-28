#include "ObjectAssetMenuEditor.h"
#include "../../../Core/EditorCommon.h"
#include "../../../../Engine/Debug/Log/SimpleLog.h"
#include "Core/AssetAssistLibrary.h"

#include <algorithm>
#include <filesystem>
#include <shellapi.h>

void FObjectAssetMenuEditor::DrawAssetActions(const std::filesystem::path& AssetPath, bool bBlueprint)
{
	if (ImGui::BeginPopupContextItem())
	{
		if (ImGui::MenuItem("Open Containing Folder"))
		{
			auto FolderPath = AssetPath.parent_path();
			FolderPath.make_preferred();
			const auto Result = reinterpret_cast<INT_PTR>(
				ShellExecuteW(nullptr, L"explore", FolderPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
			if (Result <= 32)
			{
				Engine_Log_Error("Could not open containing folder: %s (ShellExecute error %d).",
					FolderPath.u8string().c_str(), static_cast<int>(Result));
			}
		}
		if (bBlueprint && ImGui::MenuItem("Delete Asset"))
		{
			PendingAssetPath = AssetPath.string();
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
