#pragma once
#include "../../Core/BlueprintToolButton/BlueprintToolButtonEditor.h"

class FObjectBlueprintToolButtonEditor :public FBlueprintToolButtonEditor
{
	typedef FBlueprintToolButtonEditor Super;
public:
	virtual void InitializeEditor();
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();
};