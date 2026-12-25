#include "BlueprintNodeMenuEditor.h"
#include "../BlueprintGraphic/GraphicBlueprintEditor.h"

void FBlueprintNodeMenuEditor::InitializeEditor()
{
}

void FBlueprintNodeMenuEditor::DrawEditor(float DeltaTime)
{
}

void FBlueprintNodeMenuEditor::ShutdownEditor()
{

}

void FBlueprintNodeMenuEditor::SetGraphicBlueprintEditor(FGraphicBlueprintEditor* InNewGraphicBlueprintEditor)
{
	auto InWeak = InNewGraphicBlueprintEditor->weak_from_this();
	if (!InWeak.expired())
	{
		GraphicBlueprintEditor = *(weak_ptr<FGraphicBlueprintEditor>*)&InWeak;
	}
}
