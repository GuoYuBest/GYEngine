#include "ToolbarEditor.h"
#include "../EditorEngine.h"
#include "../MaterialEditor/MaterialEditor.h"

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
			if (ImGui::MenuItem("Material Editor"))
			{
				MaterialEditor::ShowEditor();
			}
			if (ImGui::MenuItem("Material Preview"))
			{
				MaterialEditor::ShowPreview();
			}
			ImGui::EndMenu();
		}

		ImGui::EndMainMenuBar();
	}
}

void FToolbarEditor::ShutdownEditor()
{

}
