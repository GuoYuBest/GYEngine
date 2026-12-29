#include "BrowseEditor.h"
#include "Editor/AssetEditor.h"
#include "Editor/FileEditor.h"
#include "Editor/Menu/AssetMenuEditor.h"

FBrowseEditor::FBrowseEditor(bool& InOpen)
	: bOpen(InOpen)
{
	AssetEditor = new FAssetEditor();
	FileEditor = new FFileEditor(FolderMenuEditor);
	AssetMenuEditor = new FAssetMenuEditor(FolderMenuEditor);
}

void FBrowseEditor::InitializeEditor()
{
	AssetEditor->InitializeEditor();
	FileEditor->InitializeEditor();
	AssetMenuEditor->InitializeEditor();
	FolderMenuEditor.InitializeEditor();
}

void FBrowseEditor::DrawEditor(float DeltaTime)
{
	if (!bOpen)
	{
		return;
	}

	const ImVec2 WorkSize = ImGui::GetMainViewport()->WorkSize;
	ImGui::SetNextWindowSize(ImVec2(WorkSize.x * 0.55f, WorkSize.y * 0.30f), ImGuiCond_FirstUseEver);

	if (ImGui::Begin("Browse Editor", &bOpen) && bOpen)
	{
		const float DirectoryWidth = ImGui::GetContentRegionAvail().x * 0.30f;
		if (ImGui::BeginChild("File Editor", ImVec2(DirectoryWidth, 0), true))
		{
			FileEditor->DrawEditor(DeltaTime);
		}
		ImGui::EndChild();

		ImGui::SameLine();

		ImGui::BeginGroup();
		if (ImGui::BeginChild("Asset Editor", ImVec2(0, -ImGui::GetFrameHeightWithSpacing())))
		{
			ImGui::Separator();
			AssetMenuEditor->DrawToolbar();
			AssetEditor->DrawEditor(DeltaTime);
			AssetMenuEditor->DrawEditor(DeltaTime);
		}
		ImGui::EndChild();
		ImGui::EndGroup();

		FolderMenuEditor.DrawEditor(DeltaTime);
		if (const auto CreatedDirectory = FolderMenuEditor.TakeCreatedDirectory(); !CreatedDirectory.empty())
		{
			FileEditor->SelectCreatedDirectory(CreatedDirectory);
		}
	}
	ImGui::End();
}

void FBrowseEditor::ShutdownEditor()
{
	AssetEditor->ShutdownEditor();
	FileEditor->ShutdownEditor();
	AssetMenuEditor->ShutdownEditor();
	FolderMenuEditor.ShutdownEditor();
}
