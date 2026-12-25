#pragma once
#include "ObjectBlueprintPin.h"

class FBoolBlueprintPin :public FObjectBlueprintPin
{
	typedef FObjectBlueprintPin Super;
public:
	FBoolBlueprintPin();

public:
	virtual void InitializeEditor(const FCanvasGeometry& InGeometry);
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();

public:
	virtual ImColor GetPinColor() const { return IM_COL32(144, 10, 10, 255); }
};