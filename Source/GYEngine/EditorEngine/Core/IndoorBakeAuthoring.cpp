#include "IndoorBakeAuthoring.h"
#include "../../Engine/Config/EngineRenderConfig.h"
#include "../../Engine/Core/IndoorBakeRecipe.h"
#include "../../Engine/EngineMinimal.h"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <string_view>

namespace
{
	struct FIndoorBakeWindow
	{
		bool bOpen = false;
		FIndoorBakeBounds Bounds;
		char Name[64] = "Room";
		char SavedBundle[256]{};
		std::filesystem::path BakingPath;
		std::string Status;
		HANDLE Process = nullptr;

		~FIndoorBakeWindow()
		{
			if (Process)
			{
				CloseHandle(Process);
			}
		}
	};

	FIndoorBakeWindow Window;

	bool IsValidName(std::string_view Name)
	{
		return !Name.empty() && Name.find_first_not_of(
			"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == std::string_view::npos;
	}

	std::wstring Quoted(const std::filesystem::path& Path)
	{
		return L"\"" + Path.wstring() + L"\"";
	}

	void ReadProcessStatus()
	{
		if (!Window.Process || WaitForSingleObject(Window.Process, 0) == WAIT_TIMEOUT)
		{
			return;
		}
		DWORD ExitCode = 1;
		GetExitCodeProcess(Window.Process, &ExitCode);
		CloseHandle(Window.Process);
		Window.Process = nullptr;
		if (ExitCode == 0)
		{
			std::snprintf(Window.SavedBundle, sizeof(Window.SavedBundle), "%s", Window.BakingPath.filename().string().c_str());
			Window.Status = "Bake saved. Apply it to the matching scene.";
		}
		else
		{
			Window.Status = "Bake failed (Python exit " + std::to_string(ExitCode) + "). Check the recipe and NumPy installation.";
		}
	}

	void StartBake(CWorld& World, const std::filesystem::path& Saved)
	{
		if (!IsValidName(Window.Name))
		{
			Window.Status = "Use letters, digits, underscore or hyphen for the bundle name.";
			return;
		}

		FILETIME FileTime{};
		GetSystemTimeAsFileTime(&FileTime);
		const auto Stamp = (uint64_t(FileTime.dwHighDateTime) << 32) | FileTime.dwLowDateTime;
		// Write a new version so an interrupted bake leaves the last valid recipe and DDS together.
		const auto BasePath = Saved / (std::string("IndoorBake_") + Window.Name + "_" +
			std::to_string(Stamp) + "_" + std::to_string(GetCurrentProcessId()));
		auto Recipe = BasePath;
		Recipe.replace_extension(".inl");
		if (!FIndoorBakeRecipe::Export(World, Window.Bounds, Recipe, Window.Status))
		{
			return;
		}

		Window.BakingPath = BasePath;
		Window.BakingPath.replace_extension(".dds");
		const std::filesystem::path EngineRoot(FEnginePathHelper::GetEngineRootPath());
		const auto Tool = EngineRoot / "Tools" / "BakeIndoorCorner.py";
		std::error_code FileError;
		if (!std::filesystem::is_regular_file(Tool, FileError))
		{
			Window.Status = "BakeIndoorCorner.py is missing.";
			return;
		}

		std::wstring Command = L"python.exe -B " + Quoted(Tool) + L" --layout " +
			Quoted(Recipe) + L" --output " + Quoted(Window.BakingPath);
		STARTUPINFOW Startup{};
		Startup.cb = sizeof(Startup);
		PROCESS_INFORMATION Child{};
		if (!CreateProcessW(nullptr, Command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
			nullptr, EngineRoot.c_str(), &Startup, &Child))
		{
			Window.Status = "Could not start Python (Windows error " + std::to_string(GetLastError()) + ").";
			return;
		}
		Window.Process = Child.hProcess;
		CloseHandle(Child.hThread);
		Window.Status = "Baking static diffuse bounce...";
	}

	void ApplyBundle(CWorld& World, const std::filesystem::path& Saved)
	{
		const std::filesystem::path Filename(Window.SavedBundle);
		if (Filename.empty() || Filename != Filename.filename() || Filename.extension() != L".dds")
		{
			Window.Status = "Enter the filename of a baked DDS in Saved.";
			return;
		}
		const auto Path = Saved / Filename;
		FIndoorBakeBounds Bounds;
		if (!FIndoorBakeRecipe::ValidateBundle(World, Path, Bounds, Window.Status))
		{
			return;
		}
		auto* Config = FEngineRenderConfig::GetRenderConfig();
		Config->IndoorBouncePath = Path;
		++Config->IndoorBakeRevision;
		Config->bIndoorLightingScene = true;
		Config->bEnableIndoorBounce = true;
		Window.Bounds = Bounds;
		Window.Status = "Applied the bake. Keep the baked geometry, colors and directional light fixed.";
	}
}

void FIndoorBakeAuthoring::Open()
{
	Window.bOpen = true;
}

void FIndoorBakeAuthoring::Draw(CWorld& World)
{
	ReadProcessStatus();
	if (!Window.bOpen)
	{
		return;
	}

	const std::filesystem::path Saved(FEnginePathHelper::GetEngineSavedPath());
	if (ImGui::Begin("Indoor Lighting Bake", &Window.bOpen, ImGuiWindowFlags_AlwaysAutoResize))
	{
		ImGui::TextWrapped("Bake one static bounce from unrotated PBR boxes, floors and one directional light.");
		ImGui::InputFloat3("Minimum bound", &Window.Bounds.Min.x);
		ImGui::InputFloat3("Maximum bound", &Window.Bounds.Max.x);
		ImGui::InputText("Bake name", Window.Name, sizeof(Window.Name));
		if (ImGui::Button("Bake and Save") && !Window.Process)
		{
			StartBake(World, Saved);
		}
		ImGui::InputText("Saved DDS", Window.SavedBundle, sizeof(Window.SavedBundle));
		if (ImGui::Button("Apply Saved Bake"))
		{
			ApplyBundle(World, Saved);
		}
		if (!Window.Status.empty())
		{
			ImGui::TextWrapped("%s", Window.Status.c_str());
		}
		ImGui::TextWrapped("Bundles are saved in Saved as a recipe and DDS pair.");
		ImGui::TextWrapped("Reopen a saved room with --test-scene indoor followed by the DDS path.");
	}
	ImGui::End();
}
