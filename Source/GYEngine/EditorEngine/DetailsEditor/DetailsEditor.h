#pragma once
#include "../Core/EditorBase.h"

class GActorObject;
class FDetailsEditor :public FEditorBase
{
public:
	FDetailsEditor();

public:
	virtual void InitializeEditor();
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();

public:
	void UpdateActorDetailsEditor(GActorObject* InUpdateActor);
};