#include "ObjectBlueprintPin.h"

FObjectBlueprintPin::FObjectBlueprintPin()
	:Super()
{
}

void FObjectBlueprintPin::InitializeEditor(const FCanvasGeometry& InGeometry)
{
	Super::InitializeEditor(InGeometry);
}

void FObjectBlueprintPin::DrawEditor(float DeltaTime)
{
	Super::DrawEditor(DeltaTime);
}

void FObjectBlueprintPin::ShutdownEditor()
{
	Super::ShutdownEditor();
}
