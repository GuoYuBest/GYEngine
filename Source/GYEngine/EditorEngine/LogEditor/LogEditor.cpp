#include "LogEditor.h"
#include "LogObject/LogSystem.h"

FLogEditor::FLogEditor(bool& InOpen)
	: bOpen(InOpen)
{
}

void FLogEditor::InitializeEditor()
{

}

void FLogEditor::DrawEditor(float DeltaTime)
{
	if (!bOpen)
	{
		return;
	}

	ImGui::SetNextWindowSize(ImVec2(500, 400), ImGuiCond_FirstUseEver);

	if (ImGui::Begin("Log", &bOpen) && bOpen)
	{
		FEditorLogSystem::Get()->Draw(DeltaTime);
	}
	ImGui::End();
}

void FLogEditor::ShutdownEditor()
{
	FEditorLogSystem::Destroy();
}