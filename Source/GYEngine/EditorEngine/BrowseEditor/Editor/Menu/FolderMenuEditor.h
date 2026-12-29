#pragma once
#include "../../../Core/EditorBase.h"

class FFolderMenuEditor : public FEditorBase
{
public:
	void InitializeEditor() override {}
	void DrawEditor(float DeltaTime) override;
	void ShutdownEditor() override {}

	void DrawContextMenu(const std::string& Directory);
	void RequestCreate(const std::string& Directory);
	std::string TakeCreatedDirectory();

private:
	enum class EDialog
	{
		None,
		Create,
		Delete
	};

	void DrawCreateDialog();
	void DrawDeleteDialog();

	EDialog PendingDialog = EDialog::None;
	std::string TargetDirectory;
	std::string CreatedDirectory;
	std::string OperationError;
	char NewFolderName[128] = {};
};
