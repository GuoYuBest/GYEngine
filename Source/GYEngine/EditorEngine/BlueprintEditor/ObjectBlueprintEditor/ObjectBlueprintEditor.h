#pragma once
#include "../Core/BlueprintEditor/BlueprintEditor.h"

class FObjectBlueprintEditor :public FBlueprintEditor
{
	typedef FBlueprintEditor Super;
public:
	FObjectBlueprintEditor();

public:
	virtual void InitializeEditor();
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();

protected:
	std::map<std::string, std::shared_ptr<FEditorBase>> Editors;
};