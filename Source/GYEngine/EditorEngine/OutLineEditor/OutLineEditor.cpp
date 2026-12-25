#include "OutLineEditor.h"
#include "../../Engine/Core/World.h"
#include "../../Engine/Actor/Core/ActorObject.h"
#include "../../Engine/Rendering/Core/DirectX/RenderingPipeline/RenderLayer/RenderLayerManage.h"
#include "../SelectEditor/OperationHandle/MoveArrow.h"
#include "../../Common/OperationHandleSelectManage.h"

extern int ActorSelected;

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
				const vector<GActorObject*> Actors = InWorld->GetActors();
				for (int i = 0; i < Actors.size(); i++)
				{
					char ObjectNameString[128] = { 0 };
					sprintf(ObjectNameString, "%s", Actors[i]->GetName().c_str());

					if (ImGui::Selectable(ObjectNameString, ActorSelected == i))
					{
						HighlightDisplayObject(Actors[i]);

						//设置选择对象
						FOperationHandleSelectManage::Get()->SetSelectedActor(Actors[i]);

						//显示操作手柄
						FOperationHandleSelectManage::Get()->ShowSelectedOperationHandle();
					}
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

void FOutLineEditor::HighlightDisplayObject(GActorObject* InObject)
{
	if (FRenderLayerManage* InLayer = GetRenderLayerManage())
	{
		InLayer->HighlightDisplayObject(InObject);
	}
}
