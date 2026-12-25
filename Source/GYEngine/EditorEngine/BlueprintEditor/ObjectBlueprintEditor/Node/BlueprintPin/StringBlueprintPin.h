#pragma once
#include "ObjectBlueprintPin.h"

class FStringBlueprintPin :public FObjectBlueprintPin
{
	typedef FObjectBlueprintPin Super;
public:
	FStringBlueprintPin();

public:
	virtual void InitializeEditor(const FCanvasGeometry& InGeometry);
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();

public:
	virtual ImColor GetPinColor() const { return IM_COL32(255, 152, 120, 255); }
};