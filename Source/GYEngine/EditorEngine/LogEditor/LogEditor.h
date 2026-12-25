#pragma once
#include "../Core/EditorBase.h"

class FLogEditor :public FEditorBase
{
public:
	explicit FLogEditor(bool& InOpen);

	virtual void InitializeEditor();
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();

private:
	bool& bOpen;
};