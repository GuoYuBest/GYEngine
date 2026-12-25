#include "BlueprintToolButtonEditor.h"
#include "../BlueprintGraphic/GraphicBlueprintEditor.h"

void FBlueprintToolButtonEditor::InitializeEditor()
{
}

void FBlueprintToolButtonEditor::DrawEditor(float DeltaTime)
{
	if (ImGui::Button("Save"))
	{
		const auto Blueprint = Graphic.lock();
		bSaveFailed = !Blueprint || !Blueprint->Save();
		if (bSaveFailed)
		{
			Engine_Log_Error("Could not save the blueprint.");
		}
		else
		{
			Engine_Log("Saved blueprint %s.", Blueprint->GetBlueprintAssetName().c_str());
		}
	}

	if (bSaveFailed)
	{
		ImGui::SameLine();
		ImGui::TextUnformatted("Save failed. Check that the asset is available and writable.");
	}
}

void FBlueprintToolButtonEditor::ShutdownEditor()
{

}

void FBlueprintToolButtonEditor::SetGraphicBlueprintEditor(FGraphicBlueprintEditor* InGraphic)
{
	Graphic = InGraphic
		? std::dynamic_pointer_cast<FGraphicBlueprintEditor>(InGraphic->weak_from_this().lock())
		: std::shared_ptr<FGraphicBlueprintEditor>();
}
