#include "OutLineEditor.h"
#include "../../Engine/Core/World.h"
#include "../../Engine/Actor/Core/ActorObject.h"
#include "../../Common/OperationHandleSelectManage.h"

FOutLineEditor::FOutLineEditor(bool& InOpen)
	: bOpen(InOpen)
{
}

void FOutLineEditor::InitializeEditor()
{

}

void FOutLineEditor::DrawEditor(float DeltaTime)
{
	if (!bOpen)
	{
		return;
	}

	if (ImGui::Begin("OutLine", &bOpen) && bOpen)
	{
		if (CWorld* InWorld = GetWorld())
		{
			if (ImGui::BeginChild("OutLine pane", ImVec2(150, 0), true))
			{
				auto* Selection = FOperationHandleSelectManage::Get();
				for (GActorObject* Actor : InWorld->GetActors())
				{
					ImGui::PushID(Actor);
					if (ImGui::Selectable(Actor->GetName().c_str(), Selection->GetSelectedActor() == Actor))
					{
						Selection->SetSelectedActor(Actor);
					}
					ImGui::PopID();
				}
			}
			ImGui::EndChild();
		}
	}
	ImGui::End();
}

void FOutLineEditor::ShutdownEditor()
{
}
