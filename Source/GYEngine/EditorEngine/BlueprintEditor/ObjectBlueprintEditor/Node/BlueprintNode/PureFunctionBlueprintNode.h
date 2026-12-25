#pragma once
#include "../../../Core/BlueprintNode/BlueprintNode.h"
#include "ObjectBlueprintNode.h"

class FPureFunctionBlueprintNode :public FObjectBlueprintNode
{
	typedef FObjectBlueprintNode Super;
public:
	FPureFunctionBlueprintNode();

public:
	virtual void InitializeEditor(const FCanvasGeometry& InGeometry);
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();

public:
	virtual ImColor GetTopFrontColor() const { return IM_COL32(100, 255, 100, 255); }
	virtual ImColor GetTopBackColor() const { return IM_COL32(100, 255, 100, 100); }
};