#include "FileEditor.h"
#include "../Core/AssetEditorCommon.h"
#include "Menu/FolderMenuEditor.h"

FFileEditor::FFileEditor()
	: FolderMenuEditor(std::make_shared<FFolderMenuEditor>())
{
}

void FFileEditor::InitializeEditor()
{
	ResetPaths();
	FolderMenuEditor->InitializeEditor();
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
	}
	else
	{
		ImGui::TextDisabled("Content directory is unavailable.");
	}
}

void FFileEditor::ShutdownEditor()
{
	FolderMenuEditor->ShutdownEditor();
	CurrentSelectAssetPath.reset();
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

	const bool Open = ImGui::TreeNodeEx(
		InDirectory->FileDirectory.c_str(), Flags, "%s", InDirectory->PathHead.c_str());
	if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
	{
		SelectDirectory(InDirectory);
	}

	FolderMenuEditor->SetPath(InDirectory->FileDirectory);
	FolderMenuEditor->DrawEditor(0.f);

	if (Open)
	{
		for (const auto& Child : InDirectory->Directorys)
		{
			DrawDirectory(Child);
		}
		ImGui::TreePop();
	}
}
