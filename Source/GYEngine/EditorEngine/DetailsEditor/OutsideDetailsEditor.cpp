#include "OutsideDetailsEditor.h"
#include "../../Common/OperationHandleSelectManage.h"

FOutsideDetailsEditor::FOutsideDetailsEditor(bool& InOpen)
	: bOpen(InOpen)
{
}

void FOutsideDetailsEditor::InitializeEditor()
{
	Super::InitializeEditor();
}

void FOutsideDetailsEditor::DrawEditor(float DeltaTime)
{
	if (bOpen)
	{
		ImGui::SetNextWindowSize(ImVec2(500, 400), ImGuiCond_FirstUseEver);

		if (ImGui::Begin("DetailsEditor", &bOpen) && bOpen)
		{
			UpdateActorDetailsEditor(FOperationHandleSelectManage::Get()->GetSelectedActor());
		}
		ImGui::End();
	}
}

void FOutsideDetailsEditor::ShutdownEditor()
{
}
