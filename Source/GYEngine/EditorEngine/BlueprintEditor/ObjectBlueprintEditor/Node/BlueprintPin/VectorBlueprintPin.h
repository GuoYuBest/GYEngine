#pragma once
#include "ObjectBlueprintPin.h"

class FVectorBlueprintPin :public FObjectBlueprintPin
{
	typedef FObjectBlueprintPin Super;
public:
	FVectorBlueprintPin();

public:
	virtual void InitializeEditor(const FCanvasGeometry& InGeometry);
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();

public:
	virtual ImColor GetPinColor() const { return IM_COL32(120, 120, 10, 255); }
};