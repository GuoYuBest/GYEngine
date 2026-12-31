#include "ToolbarEditor.h"
#include "../EditorEngine.h"
#include "../MaterialEditor/MaterialEditor.h"
#include "../Core/IndoorBakeAuthoring.h"
#include "../Common/OperationHandleSelectManage.h"
#include "../../Engine/Interface/DirectXDeviceInterfece.h"
#include "../../Engine/Actor/Light/RectLight.h"
#include "../../Engine/Core/Camera.h"
#include "../../Engine/Core/GameProject.h"
#include "../../Engine/Core/World.h"
#include "../../Engine/Platform/Windows/WindowsEngine.h"
#include "../../Engine/Mesh/Core/Mesh.h"
#include "../../Engine/Mesh/Core/Material/Material.h"
#include "../../Engine/Config/EngineRenderConfig.h"
#include "../../Engine/Debug/Log/SimpleLog.h"
#include "imgui_internal.h"

#include <algorithm>
#include <cmath>
#include <commdlg.h>
#include <shellapi.h>
#include <cstdint>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
	std::optional<std::filesystem::path> PendingLevelPath;
	std::string LevelSwitchError;

	CMaterial* GetSelectedMaterial()
	{
		auto* Actor = dynamic_cast<GMesh*>(FOperationHandleSelectManage::Get()->GetSelectedActor());
		auto* Materials = Actor ? Actor->GetMaterials() : nullptr;
		return Materials && !Materials->empty() ? Materials->front() : nullptr;
	}

	bool LaunchSceneWindow(const std::wstring& Arguments, std::string& Error)
	{
		std::wstring Executable(32768, L'\0');
		const DWORD Length = GetModuleFileNameW(nullptr, Executable.data(), static_cast<DWORD>(Executable.size()));
		if (!Length || Length == Executable.size())
		{
			Error = "Could not locate the GYEngine executable.";
			return false;
		}
		Executable.resize(Length);
		const auto Result = reinterpret_cast<INT_PTR>(
			ShellExecuteW(IDirectXDeviceInterfece{}.GetMainWindowHandle(), L"open",
				Executable.c_str(), Arguments.c_str(), nullptr, SW_SHOWNORMAL));
		if (Result <= 32)
		{
			Error = "Could not launch GYEngine (shell error " + std::to_string(Result) + ").";
			return false;
		}
		return true;
	}

	std::wstring ProjectArguments(const std::filesystem::path& ProjectFile)
	{
		return L"--project \"" + ProjectFile.wstring() + L"\"";
	}

	std::filesystem::path ChooseFilePath(const std::filesystem::path& Directory, std::wstring FileName,
		const wchar_t* Filter, const wchar_t* Extension, const wchar_t* Title,
		bool bSave, bool bConfirmReplace, std::string& Error)
	{
		FileName.resize(32768, L'\0');
		OPENFILENAMEW Dialog{};
		Dialog.lStructSize = sizeof(Dialog);
		Dialog.hwndOwner = IDirectXDeviceInterfece{}.GetMainWindowHandle();
		Dialog.lpstrFilter = Filter;
		Dialog.nFilterIndex = 1;
		Dialog.lpstrInitialDir = Directory.empty() ? nullptr : Directory.c_str();
		Dialog.lpstrFile = FileName.data();
		Dialog.nMaxFile = static_cast<DWORD>(FileName.size());
		Dialog.lpstrTitle = Title;
		Dialog.Flags = OFN_EXPLORER | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR |
			(!bSave ? OFN_FILEMUSTEXIST : 0) | (bSave && bConfirmReplace ? OFN_OVERWRITEPROMPT : 0);
		if (!(bSave ? GetSaveFileNameW(&Dialog) : GetOpenFileNameW(&Dialog)))
		{
			const DWORD DialogError = CommDlgExtendedError();
			if (DialogError)
			{
				Error = "Could not open the file picker (Windows error " + std::to_string(DialogError) + ").";
			}
			return {};
		}

		std::filesystem::path Path(FileName.c_str());
		if (bSave && !Path.has_extension())
		{
			Path.replace_extension(Extension);
			if (bConfirmReplace)
			{
				std::error_code PathError;
				const bool bExists = std::filesystem::exists(Path, PathError);
				if (PathError)
				{
					Error = "Could not check the save destination.";
					return {};
				}
				if (bExists && MessageBoxW(Dialog.hwndOwner, (L"Replace " + Path.filename().wstring() + L"?").c_str(),
					Title, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
				{
					return {};
				}
			}
		}
		if (_wcsicmp(Path.extension().c_str(), Extension) != 0)
		{
			Error = "Choose a file with the " + std::filesystem::path(Extension).u8string() + " extension.";
			return {};
		}
		return Path;
	}

	std::filesystem::path ChooseLevelPath(const std::filesystem::path& CurrentPath, bool bSave, std::string& Error,
		const wchar_t* Title = nullptr)
	{
		auto Directory = CurrentPath.empty() ? CLevel::GetContentDirectory() : CurrentPath.parent_path();
		std::error_code DirectoryError;
		if (!std::filesystem::is_directory(Directory, DirectoryError))
		{
			Directory = FEnginePathHelper::GetEngineContentPath();
		}
		std::wstring FileName;
		if (bSave)
		{
			FileName = CurrentPath.empty() ? L"Untitled.gylevel" : CurrentPath.filename().wstring();
		}
		return ChooseFilePath(Directory, std::move(FileName), L"GYEngine Level (*.gylevel)\0*.gylevel\0",
			CLevel::FileExtension, Title ? Title : (bSave ? L"Save Level As" : L"Open Level"), bSave, true, Error);
	}

	void SaveStartupLevel(const std::filesystem::path& Path, std::string& Message)
	{
		if (FGameProject::SetStartupLevel(Path, Message))
		{
			Message = "Startup Level set to " + Path.filename().u8string() + ". Reopen the project to load it.";
		}
	}

	void OpenProjectWindow(bool bCreate, std::string& Message)
	{
		const auto* ActiveProject = FGameProject::GetActive();
		const auto Parent = ActiveProject ? ActiveProject->FilePath.parent_path().parent_path() : std::filesystem::path{};
		auto ProjectFile = ChooseFilePath(Parent, bCreate ? L"MyGame.gyproject" : L"",
			L"GYEngine Project (*.gyproject)\0*.gyproject\0", FGameProject::FileExtension,
			bCreate ? L"New Project - Choose Parent Folder and Project Name" : L"Open Project",
			bCreate, false, Message);
		if (ProjectFile.empty())
		{
			return;
		}
		if (bCreate)
		{
			ProjectFile = ProjectFile.parent_path() / ProjectFile.stem() / ProjectFile.filename();
			if (!FGameProject::Create(ProjectFile, Message))
			{
				return;
			}
		}
		else
		{
			FGameProject Project;
			if (!FGameProject::Read(ProjectFile, Project, Message))
			{
				return;
			}
			ProjectFile = Project.FilePath;
			std::error_code FileError;
			if (ActiveProject && std::filesystem::equivalent(ProjectFile, ActiveProject->FilePath, FileError))
			{
				return;
			}
		}
		if (!LaunchSceneWindow(ProjectArguments(ProjectFile), Message) && bCreate)
		{
			Message = "Project created at " + ProjectFile.u8string() + ".\n" + Message;
		}
	}

	bool SaveCurrentLevel(CWorld& World, bool bSaveAs, std::string& Error)
	{
		std::filesystem::path Path = World.GetLevelPath();
		if (bSaveAs || Path.empty())
		{
			Path = ChooseLevelPath(Path, true, Error);
		}
		if (Path.empty())
		{
			return false;
		}
		if (!FGameProject::IsProjectLevel(Path, false))
		{
			Error = "Save the Level inside the active project's Content folder.";
			return false;
		}
		if (!World.SaveLevel(Path, Error))
		{
			return false;
		}
		const auto* Project = FGameProject::GetActive();
		const auto Title = L"GYEngine - " + (Project ? Project->FilePath.stem().wstring() + L" - " : L"") + Path.stem().wstring();
		SetWindowTextW(IDirectXDeviceInterfece{}.GetMainWindowHandle(), Title.c_str());
		return true;
	}

	void QueuePendingLevel(std::string& Error)
	{
		auto* Engine = IDirectXDeviceInterfece{}.GetEngine();
		if (Engine)
		{
			if (!Engine->QueueLevelSwitch(*PendingLevelPath, Error) && Error.empty())
			{
				Error = "Could not queue the requested Level.";
			}
		}
		else
		{
			Error = "The editor is not ready to open a Level.";
		}
		PendingLevelPath.reset();
	}
}

bool LevelEditor::OpenLevel(const std::filesystem::path& Path, std::string& Error)
{
	if (const auto* Engine = IDirectXDeviceInterfece{}.GetEngine();
		Engine && (Engine->IsPlaying() || Engine->HasPendingPlayTransition()))
	{
		Error = "Stop Play before opening another Level.";
		return false;
	}
	std::error_code FileError;
	if (!std::filesystem::is_regular_file(Path, FileError))
	{
		Error = "Could not find the Level file: " + Path.filename().u8string();
		return false;
	}
	if (!FGameProject::IsProjectLevel(Path, true))
	{
		Error = "Open a Level from the active project's Content folder.";
		return false;
	}
	if (PendingLevelPath)
	{
		Error = "A Level switch is already pending.";
		return false;
	}
	PendingLevelPath = Path;
	return true;
}

void LevelEditor::ReportSwitchError(std::string Error)
{
	LevelSwitchError = std::move(Error);
}

void FToolbarEditor::InitializeEditor()
{

}

void FToolbarEditor::StartGamePackage(const std::filesystem::path& LevelPath, std::string& Message)
{
	const auto* Project = FGameProject::GetActive();
	const auto Root = std::filesystem::path(FEnginePathHelper::GetEngineShadersPath()).parent_path();
	const auto Script = Root / L"Tools" / L"PackageGame.ps1";
	std::error_code FileError;
	if (!std::filesystem::is_regular_file(Script, FileError))
	{
		Message = "Game packaging requires Tools/PackageGame.ps1 from the GYEngine development repository.";
		return;
	}

	wchar_t SystemDirectory[MAX_PATH]{};
	const UINT DirectoryLength = GetSystemDirectoryW(SystemDirectory, MAX_PATH);
	if (!DirectoryLength || DirectoryLength >= MAX_PATH)
	{
		Message = "Could not locate Windows PowerShell.";
		return;
	}
	const auto PowerShell = std::filesystem::path(SystemDirectory) / L"WindowsPowerShell" / L"v1.0" / L"powershell.exe";
	const std::filesystem::path Saved(FEnginePathHelper::GetEngineSavedPath());
	std::filesystem::create_directories(Saved, FileError);
	if (FileError)
	{
		Message = "Could not create the game packaging log directory.";
		return;
	}

	FILETIME FileTime{};
	GetSystemTimeAsFileTime(&FileTime);
	const auto Stamp = (std::uint64_t(FileTime.dwHighDateTime) << 32) | FileTime.dwLowDateTime;
	const auto JobPath = Saved / (L"PackageGame-" + std::to_wstring(Stamp) + L"-" + std::to_wstring(GetCurrentProcessId()));
	PackageLogPath = JobPath;
	PackageLogPath.replace_extension(L".log");
	PackageResultPath = JobPath;
	PackageResultPath.replace_extension(L".result");

	SECURITY_ATTRIBUTES Channels{ sizeof(Channels), nullptr, TRUE };
	const HANDLE LogFile = CreateFileW(PackageLogPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &Channels,
		CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (LogFile == INVALID_HANDLE_VALUE)
	{
		Message = "Could not create the game packaging log (Windows error " + std::to_string(GetLastError()) + ").";
		return;
	}
	const std::unique_ptr<void, decltype(&CloseHandle)> ScopedLog(LogFile, &CloseHandle);
	const HANDLE NullInput = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &Channels,
		OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (NullInput == INVALID_HANDLE_VALUE)
	{
		Message = "Could not prepare input for game packaging (Windows error " + std::to_string(GetLastError()) + ").";
		return;
	}
	const std::unique_ptr<void, decltype(&CloseHandle)> ScopedInput(NullInput, &CloseHandle);

	// The child inherits its log and null input only.
	SIZE_T AttributeBytes = 0;
	InitializeProcThreadAttributeList(nullptr, 1, 0, &AttributeBytes);
	std::vector<unsigned char> AttributeStorage(AttributeBytes);
	STARTUPINFOEXW Startup{};
	Startup.StartupInfo.cb = sizeof(Startup);
	Startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
	Startup.StartupInfo.hStdInput = NullInput;
	Startup.StartupInfo.hStdOutput = LogFile;
	Startup.StartupInfo.hStdError = LogFile;
	Startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(AttributeStorage.data());
	if (!AttributeBytes || !InitializeProcThreadAttributeList(Startup.lpAttributeList, 1, 0, &AttributeBytes))
	{
		Message = "Could not prepare game packaging process attributes.";
		return;
	}
	const std::unique_ptr<_PROC_THREAD_ATTRIBUTE_LIST, decltype(&DeleteProcThreadAttributeList)> Attributes(
		Startup.lpAttributeList, &DeleteProcThreadAttributeList);
	HANDLE ChildHandles[] = { NullInput, LogFile };
	if (!UpdateProcThreadAttribute(Startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
		ChildHandles, sizeof(ChildHandles), nullptr, nullptr))
	{
		Message = "Could not attach the game packaging log.";
		return;
	}

	// All quoted paths name files and therefore cannot contain quotes or end in a backslash.
	const auto& SourcePath = Project ? Project->FilePath : LevelPath;
	const wchar_t* SourceArgument = Project ? L" -Project \"" : L" -Level \"";
	std::wstring Command = L"\"" + PowerShell.wstring() + L"\" -NoProfile -NonInteractive -ExecutionPolicy RemoteSigned -File \"" +
		Script.wstring() + L"\"" + SourceArgument + SourcePath.wstring() + L"\" -ResultFile \"" + PackageResultPath.wstring() + L"\"";
	PROCESS_INFORMATION Child{};
	if (!CreateProcessW(PowerShell.c_str(), Command.data(), nullptr, nullptr, TRUE,
		CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, Root.c_str(), &Startup.StartupInfo, &Child))
	{
		Message = "Could not start game packaging (Windows error " + std::to_string(GetLastError()) + ").";
		return;
	}
	CloseHandle(Child.hThread);
	PackageProcess.reset(Child.hProcess);
}

void FToolbarEditor::UpdateGamePackage(std::string& Message)
{
	if (!PackageProcess)
	{
		return;
	}
	const DWORD WaitResult = WaitForSingleObject(PackageProcess.get(), 0);
	if (WaitResult == WAIT_TIMEOUT)
	{
		return;
	}
	DWORD ExitCode = 1;
	const bool bSucceeded = WaitResult == WAIT_OBJECT_0 && GetExitCodeProcess(PackageProcess.get(), &ExitCode) && ExitCode == 0;
	PackageProcess.reset();
	std::ifstream Receipt(PackageResultPath, std::ios::binary);
	std::string ZipPath;
	if (bSucceeded && std::getline(Receipt, ZipPath) && !ZipPath.empty())
	{
		Message = "Game package saved:\n" + ZipPath;
	}
	else
	{
		Message = "Game packaging failed. See the log:\n" + PackageLogPath.u8string();
	}
}

void FToolbarEditor::DrawViewportPlayControls(const ImVec2& ScenePosition, const ImVec2& SceneSize)
{
	if (SceneSize.x <= 0.f || SceneSize.y <= 0.f)
	{
		return;
	}

	auto* Engine = IDirectXDeviceInterfece{}.GetEngine();
	const bool bPlaying = Engine && Engine->IsPlaying();
	const bool bCanTogglePlay = Engine && Engine->GetWorld() && !Engine->HasPendingPlayTransition() &&
		(bPlaying || (!PendingLevelPath && !bPromptForLevelSwitch));
	const float ButtonWidth = (std::min)(SceneSize.x, ImGui::GetFontSize() * 5.f);
	ImGui::SetNextWindowPos(ImVec2(ScenePosition.x + (SceneSize.x - ButtonWidth) * 0.5f,
		ScenePosition.y + ImGui::GetFontSize() * 0.5f));
	ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
	const ImGuiWindowFlags Flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
		ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoFocusOnAppearing;
	if (ImGui::Begin("##ViewportPlayControls", nullptr, Flags))
	{
		ImGui::BeginDisabled(!bCanTogglePlay);
		if (ImGui::Button(bPlaying ? "Stop" : "Play", ImVec2(ButtonWidth, 0.f)))
		{
			std::string Error;
			if (bPlaying)
			{
				Engine->QueueStop(Error);
			}
			else
			{
				Engine->QueuePlay(Error);
			}
			if (!Error.empty())
			{
				LevelSwitchError = std::move(Error);
			}
		}
		ImGui::EndDisabled();
	}
	ImGui::End();
	ImGui::PopStyleVar(2);
}

void FToolbarEditor::DrawEditor(float DeltaTime)
{
	auto* Engine = IDirectXDeviceInterfece{}.GetEngine();
	const bool bPlaying = Engine && Engine->IsPlaying();
	const bool bPlayPending = Engine && Engine->HasPendingPlayTransition();
	const bool bCanEdit = !bPlaying && !bPlayPending;
	auto* World = Engine ? Engine->GetWorld() : nullptr;
	const auto* Project = FGameProject::GetActive();
	std::string LevelMessage = std::exchange(LevelSwitchError, {});
	const auto& IO = ImGui::GetIO();
	const bool bEditorShortcuts = bCanEdit && World && !IO.WantTextInput && !ImGui::GetTopMostPopupModal();
	bool bSaveLevel = bEditorShortcuts &&
		IO.KeyMods == ImGuiModFlags_Ctrl && ImGui::IsKeyPressed(ImGuiKey_S, false);
	bool bUndo = bEditorShortcuts && IO.KeyMods == ImGuiModFlags_Ctrl && ImGui::IsKeyPressed(ImGuiKey_Z, false);
	bool bRedo = bEditorShortcuts && ((IO.KeyMods == ImGuiModFlags_Ctrl && ImGui::IsKeyPressed(ImGuiKey_Y, false)) ||
		(IO.KeyMods == (ImGuiModFlags_Ctrl | ImGuiModFlags_Shift) && ImGui::IsKeyPressed(ImGuiKey_Z, false)));
	bool bDuplicate = bEditorShortcuts && IO.KeyMods == ImGuiModFlags_Ctrl && ImGui::IsKeyPressed(ImGuiKey_D, false);
	bool bRename = bEditorShortcuts && IO.KeyMods == 0 && ImGui::IsKeyPressed(ImGuiKey_F2, false);
	bool bSavePrefab = false;
	bool bPlacePrefab = false;
	auto* Selection = FOperationHandleSelectManage::Get();
	const auto& Selected = Selection->GetSelectedActors();
	bool bSaveLevelAs = false;
	if (!bPlaying)
	{
		UpdateGamePackage(LevelMessage);
	}
	if (ImGui::BeginMainMenuBar())
	{
		if (ImGui::BeginMenu("Edit", bCanEdit && World))
		{
			bUndo |= ImGui::MenuItem("Undo", "Ctrl+Z", false, Engine->CanUndo(false));
			bRedo |= ImGui::MenuItem("Redo", "Ctrl+Y", false, Engine->CanUndo(true));
			ImGui::Separator();
			bRename |= ImGui::MenuItem("Rename Actor...", "F2", false, Selected.size() == 1);
			bDuplicate |= ImGui::MenuItem("Duplicate Selection", "Ctrl+D", false, !Selected.empty());
			if (ImGui::MenuItem("Delete Selection", "Delete", false, !Selected.empty()))
			{
				Engine->QueueActorDeletion(Selected, LevelMessage);
			}
			ImGui::Separator();
			bSavePrefab = ImGui::MenuItem("Save Selection as Prefab...", nullptr, false, !Selected.empty());
			bPlacePrefab = ImGui::MenuItem("Place Prefab...");
			ImGui::Separator();
			bool bSnap = Selection->GetGridSize() > 0.f;
			if (ImGui::MenuItem("Snap to Grid", nullptr, &bSnap))
			{
				Selection->SetGridSize(bSnap ? LastGridSize : 0.f);
			}
			if (bSnap && ImGui::DragFloat("Grid Size", &LastGridSize, .1f, .01f, 10000.f, "%.3f",
				ImGuiSliderFlags_AlwaysClamp))
			{
				Selection->SetGridSize(LastGridSize);
			}
			ImGui::EndMenu();
		}
		if (ImGui::BeginMenu("Project", bCanEdit))
		{
			if (ImGui::MenuItem("New Project..."))
			{
				OpenProjectWindow(true, LevelMessage);
			}
			if (ImGui::MenuItem("Open Project..."))
			{
				OpenProjectWindow(false, LevelMessage);
			}
			if (Project)
			{
				ImGui::Separator();
				if (ImGui::BeginMenu("Render Pipeline"))
				{
					const auto RunningPipeline = FEngineRenderConfig::GetRenderConfig()->RenderPipeline;
					if (RunningPipeline != Project->RenderPipeline)
					{
						ImGui::TextDisabled("Reopen to apply. Currently running: %s",
							RunningPipeline == ERenderPipeline::Forward ? "Forward" : "Deferred");
					}
					const struct { ERenderPipeline Pipeline; const char* Label; } Options[] = {
						{ ERenderPipeline::Forward, "Forward" },
						{ ERenderPipeline::Deferred, "Deferred" }
					};
					for (const auto& Option : Options)
					{
						const bool bSelected = Project->RenderPipeline == Option.Pipeline;
						if (ImGui::MenuItem(Option.Label, nullptr, bSelected, !bSelected) &&
							FGameProject::SetRenderPipeline(Option.Pipeline, LevelMessage))
						{
							LevelMessage = std::string("Render pipeline saved: ") + Option.Label +
								(Option.Pipeline == RunningPipeline ? "." : ". Reopen the project to apply it.");
						}
					}
					ImGui::EndMenu();
				}
				if (ImGui::MenuItem("Generate IDE Solution") &&
					FGameProject::GenerateSolution(Project->FilePath, LevelMessage))
				{
					LevelMessage = "Generated " + Project->FilePath.stem().u8string() + ".sln in the project folder.";
				}
				if (FGameProject::HasTypeScript())
				{
					if (ImGui::MenuItem("Compile TypeScript"))
					{
						std::filesystem::path Script;
						if (FGameProject::CompileTypeScript(Script, LevelMessage) && !Script.empty())
						{
							LevelMessage = "TypeScript compiled to Saved/ScriptBuild/Game.js.";
						}
					}
				}
				else if (ImGui::MenuItem("Enable TypeScript...") &&
					FGameProject::EnableTypeScript(Project->FilePath, LevelMessage))
				{
					LevelMessage = "TypeScript is ready in Scripts/main.ts.";
				}
				ImGui::Separator();
				const auto StartupLevel = Project->StartupLevel.lexically_relative(Project->FilePath.parent_path()).generic_u8string();
				ImGui::TextDisabled("Startup Level: %s", StartupLevel.c_str());
				if (ImGui::MenuItem("Choose Startup Level..."))
				{
					const auto Path = ChooseLevelPath(Project->StartupLevel, false, LevelMessage, L"Choose Startup Level");
					if (!Path.empty())
					{
						SaveStartupLevel(Path, LevelMessage);
					}
				}
				if (ImGui::MenuItem("Set Current Level as Startup", nullptr, false, World && !World->GetLevelPath().empty()))
				{
					if (World->HasUnsavedLevelChanges())
					{
						LevelMessage = "Save the current Level before setting it as the startup Level.";
					}
					else
					{
						SaveStartupLevel(World->GetLevelPath(), LevelMessage);
					}
				}
				if (ImGui::MenuItem(PackageProcess ? "Packaging Game..." : "Package Game...", nullptr, false, !PackageProcess))
				{
					FGameProject SavedProject;
					if (FGameProject::Read(Project->FilePath, SavedProject, LevelMessage))
					{
						std::error_code FileError;
						if (World && !World->GetLevelPath().empty() &&
							std::filesystem::equivalent(World->GetLevelPath(), SavedProject.StartupLevel, FileError) &&
							World->HasUnsavedLevelChanges())
						{
							LevelMessage = "Save changes to the startup Level before packaging it.";
						}
						else
						{
							StartGamePackage(SavedProject.StartupLevel, LevelMessage);
						}
					}
				}
			}
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Windows", bCanEdit))
		{
			ImGui::MenuItem("Place Actors", nullptr, &WindowVisibility.bPlaceActors);
			ImGui::MenuItem("OutLine", nullptr, &WindowVisibility.bOutLine);
			ImGui::MenuItem("DetailsEditor", nullptr, &WindowVisibility.bDetails);
			ImGui::MenuItem("Browse Editor", nullptr, &WindowVisibility.bBrowse);
			ImGui::MenuItem("Log", nullptr, &WindowVisibility.bLog);
			ImGui::MenuItem("Performance Details", nullptr, &WindowVisibility.bPerformanceDetails);
			if (ImGui::MenuItem("Material Editor"))
			{
				MaterialEditor::ShowEditor();
			}
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Scenes", bCanEdit))
		{
			if (ImGui::MenuItem("New Level"))
			{
				LaunchSceneWindow(Project ? ProjectArguments(Project->FilePath) + L" --new-level" : L"--new-level", LevelMessage);
			}
			if (ImGui::MenuItem("Open Level..."))
			{
				const auto Path = ChooseLevelPath(World ? World->GetLevelPath() : std::filesystem::path{}, false, LevelMessage);
				if (!Path.empty())
				{
					LevelEditor::OpenLevel(Path, LevelMessage);
				}
			}
			bSaveLevel |= ImGui::MenuItem("Save Level", "Ctrl+S", false, World != nullptr);
			bSaveLevelAs = ImGui::MenuItem("Save Level As...", nullptr, false, World != nullptr);
			if (!Project && ImGui::MenuItem(PackageProcess ? "Packaging Game..." : "Package Game...", nullptr, false, !PackageProcess))
			{
				const auto CurrentPath = World ? World->GetLevelPath() : std::filesystem::path{};
				const auto Path = ChooseLevelPath(CurrentPath, false, LevelMessage, L"Choose Startup Level");
				if (!Path.empty())
				{
					std::error_code FileError;
					if (World && !CurrentPath.empty() && std::filesystem::equivalent(Path, CurrentPath, FileError) &&
						World->HasUnsavedLevelChanges())
					{
						LevelMessage = "Save changes to the current Level before packaging it.";
					}
					else
					{
						StartGamePackage(Path, LevelMessage);
					}
				}
			}
			const struct { const char* Label; const wchar_t* Filename; } BuiltInLevels[] = {
				{ "Gallery", L"Gallery.gylevel" },
				{ "Material Test", L"MaterialTest.gylevel" },
				{ "Outdoor Shadow Test", L"OutdoorShadowTest.gylevel" },
				{ "Indoor Corner Test", L"IndoorCornerTest.gylevel" },
				{ "Alternate Indoor Test", L"AlternateIndoorTest.gylevel" },
				{ "Advanced Lighting Test", L"AdvancedLightingTest.gylevel" }
			};
			if (!Project)
			{
				ImGui::Separator();
				for (const auto& Entry : BuiltInLevels)
				{
					if (ImGui::MenuItem(Entry.Label))
					{
						LevelEditor::OpenLevel(CLevel::GetContentDirectory() / Entry.Filename, LevelMessage);
					}
				}
			}
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Lighting", bCanEdit))
		{
			FEngineRenderConfig* Config = FEngineRenderConfig::GetRenderConfig();
			ImGui::MenuItem("Screen-Space Ambient Occlusion", nullptr, &Config->bEnableSSAO);
			if (Config->bIndoorLightingScene)
			{
				ImGui::MenuItem("Indoor Diffuse Bounce", nullptr, &Config->bEnableIndoorBounce);
			}
			if (ImGui::MenuItem("Indoor Bake..."))
			{
				FIndoorBakeAuthoring::Open();
			}
			if (ImGui::BeginMenu("Environment and Reflections"))
			{
				static char Key[256] = {};
				ImGui::InputText("Sky cube key", Key, sizeof(Key));
				if (ImGui::Button("Use sky"))
				{
					Config->SkyTextureKey = Key;
				}
				ImGui::SameLine();
				if (ImGui::Button("Use scene sky"))
				{
					Config->SkyTextureKey.clear();
				}
				float SkyLightIntensity = Config->SkyLightIntensity;
				if (ImGui::SliderFloat("Sky Light Intensity", &SkyLightIntensity, 0.f,
					FEngineRenderConfig::MaximumSkyLightIntensity, "%.2fx", ImGuiSliderFlags_AlwaysClamp) &&
					std::isfinite(SkyLightIntensity))
				{
					Config->SkyLightIntensity = std::clamp(SkyLightIntensity, 0.f, FEngineRenderConfig::MaximumSkyLightIntensity);
				}
				if (ImGui::IsItemHovered())
				{
					ImGui::SetTooltip("Scales ambient sky lighting and PBR sky reflections. The sky background keeps its brightness.");
				}
				ImGui::MenuItem("Local Reflection Probes", nullptr, &Config->bEnableLocalReflectionProbes);
				ImGui::MenuItem("Screen-Space Reflections", nullptr, &Config->bEnableScreenSpaceReflections);
				ImGui::EndMenu();
			}
			ImGui::MenuItem("Cascaded Directional Shadows", nullptr, &Config->bEnableCascadedShadows);
			ImGui::MenuItem("Planar Soft Shadows", nullptr, &Config->bEnableSoftShadows);
			ImGui::MenuItem("Point Shadow Filtering", nullptr, &Config->bEnablePointShadowFiltering);
			ImGui::MenuItem("Volumetric Lighting", nullptr, &Config->bEnableVolumetricLighting);
			ImGui::MenuItem("Screen-Space Diffuse Bounce", nullptr, &Config->bEnableScreenSpaceIndirectLighting);
			if (World && World->GetCamera() && ImGui::MenuItem("Add Rectangle Light"))
			{
				auto* Camera = World->GetCamera();
				auto* Light = World->CreateActorObject<GRectLight>();
				if (Light)
				{
					const XMFLOAT3 Position = Camera->GetPosition();
					const XMFLOAT3 Forward = Camera->GetForwardVector();
					Light->SetPosition(XMFLOAT3(Position.x + 4.f * Forward.x,
						Position.y + 4.f * Forward.y, Position.z + 4.f * Forward.z));
					Light->SetLightIntensity(fvector_3d(3.f, 3.f, 3.f));
				}
			}
			if (auto* Material = GetSelectedMaterial(); ImGui::BeginMenu("Selected Material", Material != nullptr))
			{
				if (ImGui::MenuItem("PBR Surface")) Material->SetMaterialType(EMaterialType::PBR);
				if (ImGui::MenuItem("Skin Diffusion")) Material->SetMaterialType(EMaterialType::SubsurfaceSkin);
				if (ImGui::MenuItem("Kajiya-Kay Hair")) Material->SetMaterialType(EMaterialType::AnisotropyKajiyaKay);
				ImGui::EndMenu();
			}
			ImGui::EndMenu();
		}

		ImGui::EndMainMenuBar();
	}
	if (bUndo || bRedo)
	{
		Engine->QueueUndo(bRedo, LevelMessage);
	}
	if (bDuplicate && !Selected.empty())
	{
		Engine->QueueActorDuplication(Selected, LevelMessage);
	}
	if (bRename && Selected.size() == 1)
	{
		RenameActorId = Selected.back()->GetActorId();
		const auto& Name = Selected.back()->GetName();
		RenameBuffer.fill(0);
		std::copy_n(Name.begin(), (std::min)(Name.size(), RenameBuffer.size() - 1), RenameBuffer.begin());
		ImGui::OpenPopup("Rename Actor");
	}
	if (ImGui::BeginPopupModal("Rename Actor", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		auto* Actor = World ? World->FindLevelActorById(RenameActorId) : nullptr;
		if (ImGui::IsWindowAppearing())
		{
			ImGui::SetKeyboardFocusHere();
		}
		const bool bSubmit = ImGui::InputText("Name", RenameBuffer.data(), RenameBuffer.size(),
			ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
		if (ImGui::Button("Rename") || bSubmit)
		{
			if (Actor && Actor->GetName() != RenameBuffer.data())
			{
				Engine->QueueActorRename(*Actor, RenameBuffer.data(), LevelMessage);
			}
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false))
		{
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
	if (bSavePrefab || bPlacePrefab)
	{
		constexpr wchar_t Filter[] = L"GYEngine Prefab (*.gyprefab)\0*.gyprefab\0\0";
		const auto Path = ChooseFilePath(FEnginePathHelper::GetEngineContentPath(),
			bSavePrefab ? L"Prefab.gyprefab" : L"", Filter, L"gyprefab",
			bSavePrefab ? L"Save Selection as Prefab" : L"Place Prefab", bSavePrefab, false, LevelMessage);
		if (!Path.empty() && bSavePrefab)
		{
			if (CLevel::SavePrefab(*World, Selected, Path, LevelMessage))
			{
				LevelMessage = "Saved prefab: " + Path.filename().u8string();
			}
		}
		else if (!Path.empty())
		{
			XMFLOAT3 Position{};
			if (!Selected.empty())
			{
				Position = Selected.back()->GetPosition();
				Position.x += (std::max)(1.f, Selection->GetGridSize());
			}
			Engine->QueuePrefabPlacement(Path, Position, LevelMessage);
		}
	}
	if (World && (bSaveLevel || bSaveLevelAs) && SaveCurrentLevel(*World, bSaveLevelAs, LevelMessage))
	{
		LevelMessage = "Saved " + World->GetLevelPath().filename().u8string() + ".";
	}
	if (!bPlaying && !bPlayPending && PendingLevelPath && !bPromptForLevelSwitch)
	{
		if (World && World->HasUnsavedLevelChanges())
		{
			bPromptForLevelSwitch = true;
			SaveBeforeSwitchError.clear();
			ImGui::OpenPopup("Unsaved Level Changes");
		}
		else
		{
			QueuePendingLevel(LevelMessage);
		}
	}
	if (!bPlaying && !bPlayPending && bPromptForLevelSwitch &&
		ImGui::BeginPopupModal("Unsaved Level Changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 360.f);
		ImGui::TextUnformatted("Save changes to the current Level before opening another Level?");
		if (!SaveBeforeSwitchError.empty())
		{
			ImGui::TextUnformatted(SaveBeforeSwitchError.c_str());
		}
		ImGui::PopTextWrapPos();

		if (ImGui::Button("Save"))
		{
			SaveBeforeSwitchError.clear();
			if (World && SaveCurrentLevel(*World, false, SaveBeforeSwitchError))
			{
				QueuePendingLevel(LevelMessage);
			}
		}
		ImGui::SameLine();
		if (ImGui::Button("Discard"))
		{
			QueuePendingLevel(LevelMessage);
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel"))
		{
			PendingLevelPath.reset();
		}
		if (!PendingLevelPath)
		{
			bPromptForLevelSwitch = false;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
	if (bPromptForLevelSwitch && !ImGui::IsPopupOpen("Unsaved Level Changes"))
	{
		PendingLevelPath.reset();
		bPromptForLevelSwitch = false;
	}
	if (!LevelMessage.empty())
	{
		LevelStatus = std::move(LevelMessage);
		ImGui::OpenPopup("Level");
	}
	if (ImGui::BeginPopupModal("Level", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 360.f);
		ImGui::TextUnformatted(LevelStatus.c_str());
		ImGui::PopTextWrapPos();
		if (ImGui::Button("OK"))
		{
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
	if (World && !bPlaying && !bPlayPending)
	{
		FIndoorBakeAuthoring::Draw(*World);
	}
}

void FToolbarEditor::ShutdownEditor()
{
	PackageProcess.reset();
	PendingLevelPath.reset();
	LevelSwitchError.clear();
}
