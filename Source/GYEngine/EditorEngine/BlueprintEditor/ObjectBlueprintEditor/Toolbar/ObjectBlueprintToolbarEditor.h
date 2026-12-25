#pragma once
#include "../../Core/BlueprintToolbarEidtor/BlueprintToolbarEditor.h"

class FObjectBlueprintToolbarEditor :public FBlueprintToolbarEditor
{
	typedef FBlueprintToolbarEditor Super;

public:
	virtual void InitializeEditor();
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();
};