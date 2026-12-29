#pragma once
#include "../../../Core/EditorBase.h"

class FFolderMenuEditor;

class FAssetMenuEditor : public FEditorBase
{
public:
	explicit FAssetMenuEditor(FFolderMenuEditor& InFolderMenuEditor) : FolderMenuEditor(InFolderMenuEditor) {}
	void InitializeEditor() override {}
	void DrawToolbar();
	void DrawEditor(float DeltaTime) override;
	void ShutdownEditor() override {}

private:
	void RequestCreateDialog();
	void RequestMaterialDialog();
	void DrawMaterialDialog();
	void ImportAsset();

	FFolderMenuEditor& FolderMenuEditor;
	char AssetName[128] = {};
	ImGuiTextFilter ClassFilter;
	int ParentClassIndex = -1;
	std::string TargetDirectory;
	std::string CreationError;
	std::string ImportStatus;
	bool bOpenCreateDialog = false;
	bool bOpenMaterialDialog = false;
};
