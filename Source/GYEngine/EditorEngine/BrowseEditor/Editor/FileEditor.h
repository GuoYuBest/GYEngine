#pragma once
#include "../../Core/EditorBase.h"

struct FFileDirectory;

class FFileEditor : public FEditorBase
{
public:
	FFileEditor();

	virtual void InitializeEditor() override;
	virtual void DrawEditor(float DeltaTime) override;
	virtual void ShutdownEditor() override;

private:
	void ResetPaths();
	void SelectDirectory(const std::shared_ptr<FFileDirectory>& InDirectory);
	void DrawDirectory(const std::shared_ptr<FFileDirectory>& InDirectory);

	std::shared_ptr<FFileDirectory> FileContentPath;
	std::string SelectedDirectoryPath;
	float CurrentFileTime = 0.f;
	std::shared_ptr<class FFolderMenuEditor> FolderMenuEditor;
};
