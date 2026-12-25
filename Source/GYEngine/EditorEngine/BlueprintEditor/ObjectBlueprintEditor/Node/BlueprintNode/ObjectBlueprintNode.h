#pragma once
#include "../../../Core/BlueprintNode/BlueprintNode.h"

class FObjectBlueprintNode :public FBlueprintNode
{
	typedef FBlueprintNode Super;
public:
	FObjectBlueprintNode();

public:
	virtual void InitializeEditor(const FCanvasGeometry& InGeometry);
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();

public:
	virtual std::shared_ptr<FBlueprintPin> MakePin(CPropertyObject* InPinProperty);
};