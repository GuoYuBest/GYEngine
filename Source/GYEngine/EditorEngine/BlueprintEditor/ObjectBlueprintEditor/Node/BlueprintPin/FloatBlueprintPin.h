#pragma once
#include "ObjectBlueprintPin.h"

class FFloatBlueprintPin :public FObjectBlueprintPin
{
	typedef FObjectBlueprintPin Super;
public:
	FFloatBlueprintPin();

public:
	virtual void InitializeEditor(const FCanvasGeometry& InGeometry);
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();

public:
	virtual ImColor GetPinColor() const { return IM_COL32(100, 255, 100, 255); }
};