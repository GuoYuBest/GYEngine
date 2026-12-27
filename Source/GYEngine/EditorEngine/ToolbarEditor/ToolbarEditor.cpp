#include "ToolbarEditor.h"
#include "../EditorEngine.h"
#include "../MaterialEditor/MaterialEditor.h"
#include "../../Engine/Config/EngineRenderConfig.h"
#include "../../Engine/Debug/Log/SimpleLog.h"

#include <shellapi.h>
#include <string>

namespace
{
	void OpenTestScene(const wchar_t* Preset)
	{
		std::wstring Executable(32768, L'\0');
		const DWORD Length = GetModuleFileNameW(nullptr, Executable.data(), static_cast<DWORD>(Executable.size()));
		if (!Length || Length == Executable.size())
		{
			Engine_Log_Error("Could not find the GYEngine executable to open the test scene.");
			return;
		}
		Executable.resize(Length);
		const std::wstring Arguments = std::wstring(L"--test-scene ") + Preset;
		const auto Result = reinterpret_cast<INT_PTR>(
			ShellExecuteW(nullptr, L"open", Executable.c_str(), Arguments.c_str(), nullptr, SW_SHOWNORMAL));
		if (Result <= 32)
		{
			Engine_Log_Error("Could not open the lighting test scene (shell error %d).", static_cast<int>(Result));
		}
	}
}

void FToolbarEditor::InitializeEditor()
{

}

void FToolbarEditor::DrawEditor(float DeltaTime)
{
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
			if (ImGui::MenuItem("Material Test"))
			{
				OpenTestScene(L"material");
			}
			if (ImGui::MenuItem("Outdoor Shadow Test"))
			{
				OpenTestScene(L"outdoor");
			}
			if (ImGui::MenuItem("Indoor Corner Test"))
			{
				OpenTestScene(L"indoor");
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
			ImGui::EndMenu();
		}

		ImGui::EndMainMenuBar();
	}
}

void FToolbarEditor::ShutdownEditor()
{

}
