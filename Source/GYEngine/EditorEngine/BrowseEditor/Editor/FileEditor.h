#pragma once
#include "../../Core/EditorBase.h"

struct FFileDirectory;
class FFolderMenuEditor;

class FFileEditor : public FEditorBase
{
public:
	explicit FFileEditor(FFolderMenuEditor& InFolderMenuEditor);

	virtual void InitializeEditor() override;
	virtual void DrawEditor(float DeltaTime) override;
	virtual void ShutdownEditor() override;
	void SelectCreatedDirectory(const std::string& Directory);

private:
	void ResetPaths();
	void SelectDirectory(const std::shared_ptr<FFileDirectory>& InDirectory);
	void DrawDirectory(const std::shared_ptr<FFileDirectory>& InDirectory);

	std::shared_ptr<FFileDirectory> FileContentPath;
	std::string SelectedDirectoryPath;
	std::string DirectoryToReveal;
	float CurrentFileTime = 0.f;
	FFolderMenuEditor& FolderMenuEditor;
};
