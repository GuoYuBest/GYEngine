#pragma once
#include "../../../Core/EditorBase.h"

class FAssetMenuEditor : public FEditorBase
{
public:
	void InitializeEditor() override {}
	void DrawCreateButton();
	void DrawEditor(float DeltaTime) override;
	void ShutdownEditor() override {}

private:
	void RequestCreateDialog();

	char AssetName[128] = {};
	ImGuiTextFilter ClassFilter;
	int ParentClassIndex = -1;
	std::string TargetDirectory;
	std::string CreationError;
	bool bOpenCreateDialog = false;
};
