#pragma once
#include "../../../Core/EditorBase.h"

class FBlueprintEditor :public FEditorBase
{
public:
	FBlueprintEditor();
public:
	virtual void InitializeEditor();
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();

public:
	bool bOpenBlueprint;
	std::string BlueprintName;
};