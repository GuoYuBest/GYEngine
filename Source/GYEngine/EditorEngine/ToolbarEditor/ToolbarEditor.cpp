#include "ToolbarEditor.h"
#include "../EditorEngine.h"
#include "../MaterialEditor/MaterialEditor.h"
#include "../Core/IndoorBakeAuthoring.h"
#include "../Common/OperationHandleSelectManage.h"
#include "../../Engine/Interface/DirectXDeviceInterfece.h"
#include "../../Engine/Actor/Light/RectLight.h"
#include "../../Engine/Core/Camera.h"
#include "../../Engine/Core/World.h"
#include "../../Engine/Platform/Windows/WindowsEngine.h"
#include "../../Engine/Mesh/Core/Mesh.h"
#include "../../Engine/Mesh/Core/Material/Material.h"
#include "../../Engine/Config/EngineRenderConfig.h"
#include "../../Engine/Debug/Log/SimpleLog.h"

#include <commdlg.h>
#include <shellapi.h>
#include <cwchar>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>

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

	std::filesystem::path ChooseLevelPath(const std::filesystem::path& CurrentPath, bool bSave, std::string& Error)
	{
		const auto& Extension = CLevel::FileExtension;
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
		FileName.resize(32768, L'\0');
		OPENFILENAMEW Dialog{};
		Dialog.lStructSize = sizeof(Dialog);
		Dialog.hwndOwner = IDirectXDeviceInterfece{}.GetMainWindowHandle();
		Dialog.lpstrFilter = L"GYEngine Level (*.gylevel)\0*.gylevel\0";
		Dialog.nFilterIndex = 1;
		Dialog.lpstrInitialDir = Directory.c_str();
		Dialog.lpstrFile = FileName.data();
		Dialog.nMaxFile = static_cast<DWORD>(FileName.size());
		Dialog.lpstrTitle = bSave ? L"Save Level As" : L"Open Level";
		Dialog.Flags = OFN_EXPLORER | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR |
			(bSave ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
		if (!(bSave ? GetSaveFileNameW(&Dialog) : GetOpenFileNameW(&Dialog)))
		{
			const DWORD DialogError = CommDlgExtendedError();
			if (DialogError)
			{
				Error = "Could not open the Level file picker (Windows error " + std::to_string(DialogError) + ").";
			}
			return {};
		}

		std::filesystem::path Path(FileName.c_str());
		if (bSave && !Path.has_extension())
		{
			Path.replace_extension(Extension);
			std::error_code PathError;
			const bool bExists = std::filesystem::exists(Path, PathError);
			if (PathError)
			{
				Error = "Could not check the Level destination.";
				return {};
			}
			if (bExists && MessageBoxW(Dialog.hwndOwner, (L"Replace " + Path.filename().wstring() + L"?").c_str(),
				L"Save Level As", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
			{
				return {};
			}
		}
		if (_wcsicmp(Path.extension().c_str(), Extension) != 0)
		{
			Error = "Choose a filename with the .gylevel extension.";
			return {};
		}
		return Path;
	}

	bool SaveCurrentLevel(CWorld& World, bool bSaveAs, std::string& Error)
	{
		std::filesystem::path Path = World.GetLevelPath();
		if (bSaveAs || Path.empty())
		{
			Path = ChooseLevelPath(Path, true, Error);
		}
		if (Path.empty() || !World.SaveLevel(Path, Error))
		{
			return false;
		}
		const auto Title = L"GYEngine - " + Path.stem().wstring();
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
	std::error_code FileError;
	if (!std::filesystem::is_regular_file(Path, FileError))
	{
		Error = "Could not find the Level file: " + Path.filename().u8string();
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

void FToolbarEditor::DrawEditor(float DeltaTime)
{
	auto* World = IDirectXDeviceInterfece{}.GetWorld();
	std::string LevelMessage = std::exchange(LevelSwitchError, {});
	if (ImGui::BeginMainMenuBar())
	{
		if (ImGui::BeginMenu("Windows"))
		{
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

		if (ImGui::BeginMenu("Scenes"))
		{
			if (ImGui::MenuItem("New Level"))
			{
				LaunchSceneWindow(L"--new-level", LevelMessage);
			}
			if (ImGui::MenuItem("Open Level..."))
			{
				const auto Path = ChooseLevelPath(World ? World->GetLevelPath() : std::filesystem::path{}, false, LevelMessage);
				if (!Path.empty())
				{
					LevelEditor::OpenLevel(Path, LevelMessage);
				}
			}
			const bool bSave = ImGui::MenuItem("Save Level", nullptr, false, World != nullptr);
			const bool bSaveAs = ImGui::MenuItem("Save Level As...", nullptr, false, World != nullptr);
			if (World && (bSave || bSaveAs))
			{
				if (SaveCurrentLevel(*World, bSaveAs, LevelMessage))
				{
					LevelMessage = "Saved " + World->GetLevelPath().filename().u8string() + ".";
				}
			}
			ImGui::Separator();
			const struct { const char* Label; const wchar_t* Filename; } BuiltInLevels[] = {
				{ "Gallery", L"Gallery.gylevel" },
				{ "Material Test", L"MaterialTest.gylevel" },
				{ "Outdoor Shadow Test", L"OutdoorShadowTest.gylevel" },
				{ "Indoor Corner Test", L"IndoorCornerTest.gylevel" },
				{ "Alternate Indoor Test", L"AlternateIndoorTest.gylevel" },
				{ "Advanced Lighting Test", L"AdvancedLightingTest.gylevel" }
			};
			for (const auto& Entry : BuiltInLevels)
			{
				if (ImGui::MenuItem(Entry.Label))
				{
					LevelEditor::OpenLevel(CLevel::GetContentDirectory() / Entry.Filename, LevelMessage);
				}
			}
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Lighting"))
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
	if (PendingLevelPath && !bPromptForLevelSwitch)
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
	if (bPromptForLevelSwitch && ImGui::BeginPopupModal("Unsaved Level Changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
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
	if (World)
	{
		FIndoorBakeAuthoring::Draw(*World);
	}
}

void FToolbarEditor::ShutdownEditor()
{
	PendingLevelPath.reset();
	LevelSwitchError.clear();
}
