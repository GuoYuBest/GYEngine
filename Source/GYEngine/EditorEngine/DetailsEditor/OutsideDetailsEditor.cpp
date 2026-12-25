#include "OutsideDetailsEditor.h"
#include "../../Engine/Actor/Core/ActorObject.h"

extern GActorObject* SelectedObject;

FOutsideDetailsEditor::FOutsideDetailsEditor(bool& InOpen)
	: bOpen(InOpen)
{
	LastSelectedObject = nullptr;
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

		if (ImGui::Begin("DetailsEditor", &bOpen) && bOpen &&
			SelectedObject && SelectedObject == LastSelectedObject)
		{
			UpdateActorDetailsEditor(SelectedObject);
		}
		ImGui::End();
	}

	LastSelectedObject = SelectedObject;
}

void FOutsideDetailsEditor::ShutdownEditor()
{
}
