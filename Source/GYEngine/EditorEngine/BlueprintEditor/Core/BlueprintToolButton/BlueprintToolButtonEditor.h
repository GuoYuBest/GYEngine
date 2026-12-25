#pragma once
#include "../../../Core/EditorBase.h"

class FGraphicBlueprintEditor;
class FBlueprintToolButtonEditor :public FEditorBase
{
public:
	virtual void InitializeEditor();
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();

public:
	void SetGraphicBlueprintEditor(FGraphicBlueprintEditor *InGraphic);

protected:
	std::weak_ptr<FGraphicBlueprintEditor> Graphic;
	bool bSaveFailed = false;
};