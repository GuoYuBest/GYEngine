#pragma once
#include "../../../Core/EditorBase.h"

class FAssetMenuEditor : public FEditorBase
{
public:
	void InitializeEditor() override {}
	void DrawToolbar();
	void DrawEditor(float DeltaTime) override;
	void ShutdownEditor() override {}

private:
	void RequestCreateDialog();
	void RequestMaterialDialog();
	void DrawMaterialDialog();
	void ImportAsset();

	char AssetName[128] = {};
	ImGuiTextFilter ClassFilter;
	int ParentClassIndex = -1;
	std::string TargetDirectory;
	std::string CreationError;
	std::string ImportStatus;
	bool bOpenCreateDialog = false;
	bool bOpenMaterialDialog = false;
};
