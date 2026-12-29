#include "FileEditor.h"
#include "../Core/AssetEditorCommon.h"
#include "Menu/FolderMenuEditor.h"

FFileEditor::FFileEditor(FFolderMenuEditor& InFolderMenuEditor)
	: FolderMenuEditor(InFolderMenuEditor)
{
}

void FFileEditor::InitializeEditor()
{
	ResetPaths();
}

void FFileEditor::DrawEditor(float DeltaTime)
{
	CurrentFileTime += DeltaTime;
	if (CurrentFileTime >= 1.f)
	{
		CurrentFileTime = 0.f;
		ResetPaths();
	}

	if (FileContentPath)
	{
		DrawDirectory(FileContentPath);
		DirectoryToReveal.clear();
	}
	else
	{
		ImGui::TextDisabled("Content directory is unavailable.");
	}

	if (ImGui::BeginPopupContextWindow("FolderTreeMenu",
		ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
	{
		if (ImGui::MenuItem("New Folder", nullptr, false, !SelectedDirectoryPath.empty()))
		{
			FolderMenuEditor.RequestCreate(SelectedDirectoryPath);
		}
		ImGui::EndPopup();
	}
}

void FFileEditor::ShutdownEditor()
{
	CurrentSelectAssetPath.reset();
}

void FFileEditor::SelectCreatedDirectory(const std::string& Directory)
{
	SelectedDirectoryPath = Directory;
	ResetPaths();
	if (SelectedDirectoryPath == Directory)
	{
		DirectoryToReveal = Directory;
	}
	CurrentFileTime = 0.f;
}

void FFileEditor::ResetPaths()
{
	FileContentPath = FFileDirectory::Scan(FEnginePathHelper::GetEngineContentPath());
	if (FileContentPath)
	{
		if (auto PreviousSelection = FileContentPath->FindDirectory(SelectedDirectoryPath))
		{
			SelectDirectory(PreviousSelection);
			return;
		}
	}
	SelectDirectory(FileContentPath);
}

void FFileEditor::SelectDirectory(const std::shared_ptr<FFileDirectory>& InDirectory)
{
	// guoyu:用目录路径保存选择，刷新后将弱引用接到新快照中的目录。
	SelectedDirectoryPath = InDirectory ? InDirectory->FileDirectory : std::string();
	CurrentSelectAssetPath = InDirectory;
}

void FFileEditor::DrawDirectory(const std::shared_ptr<FFileDirectory>& InDirectory)
{
	ImGuiTreeNodeFlags Flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
	if (SelectedDirectoryPath == InDirectory->FileDirectory)
	{
		Flags |= ImGuiTreeNodeFlags_Selected;
	}
	if (InDirectory == FileContentPath)
	{
		Flags |= ImGuiTreeNodeFlags_DefaultOpen;
	}
	if (InDirectory->Directorys.empty())
	{
		Flags |= ImGuiTreeNodeFlags_Leaf;
	}
	else if (DirectoryToReveal.compare(0, InDirectory->FileDirectory.size(), InDirectory->FileDirectory) == 0)
	{
		ImGui::SetNextItemOpen(true, ImGuiCond_Always);
	}

	const bool Open = ImGui::TreeNodeEx(
		InDirectory->FileDirectory.c_str(), Flags, "%s", InDirectory->PathHead.c_str());
	if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
	{
		SelectDirectory(InDirectory);
	}

	FolderMenuEditor.DrawContextMenu(InDirectory->FileDirectory);

	if (Open)
	{
		for (const auto& Child : InDirectory->Directorys)
		{
			DrawDirectory(Child);
		}
		ImGui::TreePop();
	}
}
