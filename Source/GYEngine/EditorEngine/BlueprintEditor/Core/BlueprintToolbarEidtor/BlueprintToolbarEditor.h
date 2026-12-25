#pragma once
#include "../../../Core/EditorBase.h"

class FBlueprintToolbarEditor :public FEditorBase
{
	typedef FEditorBase Super;

public:
	virtual void InitializeEditor();
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();
};