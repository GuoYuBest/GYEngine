#pragma once
#include "../Core/EditorBase.h"

#include <string>
#include <filesystem>

namespace LevelEditor
{
	bool OpenLevel(const std::filesystem::path& Path, std::string& Error);
	void ReportSwitchError(std::string Error);
}

struct FEditorWindowVisibility;

class FToolbarEditor :public FEditorBase
{
public:
	explicit FToolbarEditor(FEditorWindowVisibility& InVisibility)
		: WindowVisibility(InVisibility)
	{
	}

	virtual void InitializeEditor();
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor() ;

private:
	void StartGamePackage(const std::filesystem::path& LevelPath, std::string& Message);
	void UpdateGamePackage(std::string& Message);

	FEditorWindowVisibility& WindowVisibility;
	std::string LevelStatus;
	std::string SaveBeforeSwitchError;
	std::filesystem::path PackageLogPath;
	std::filesystem::path PackageResultPath;
	std::unique_ptr<void, decltype(&CloseHandle)> PackageProcess{ nullptr, &CloseHandle };
	bool bPromptForLevelSwitch = false;
};
