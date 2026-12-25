#pragma once
#include "../../Engine/EngineMinimal.h"

class FEditorBase :public std::enable_shared_from_this<FEditorBase>
{
public:
	virtual void InitializeEditor() = 0;
	virtual void DrawEditor(float DeltaTime) = 0;
	virtual void ShutdownEditor() = 0;
};