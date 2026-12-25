#pragma once
#include "../../../Core/EditorBase.h"

class FFolderMenuEditor : public FEditorBase
{
public:
	void InitializeEditor() override {}
	void DrawEditor(float DeltaTime) override;
	void ShutdownEditor() override {}

	void SetPath(const std::string& InPath) { Path = InPath; }

private:
	std::string Path;
	std::string OperationError;
	char NewFolderName[128] = {};
};
