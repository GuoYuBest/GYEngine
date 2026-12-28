#pragma once
#include "../../../Core/EditorBase.h"

#include <filesystem>

class FObjectAssetMenuEditor : public FEditorBase
{
public:
	void InitializeEditor() override {}
	void DrawEditor(float DeltaTime) override;
	void ShutdownEditor() override;

	void DrawAssetActions(const std::filesystem::path& AssetPath, bool bBlueprint);

private:
	std::string PendingAssetPath;
	std::string OperationError;
	bool bOpenDeleteDialog = false;
};
