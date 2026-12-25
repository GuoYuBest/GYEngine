#pragma once
#include "../Core/EditorBase.h"

struct FEditorWindowVisibility;

class FToolbarEditor :public FEditorBase
{
public:
	explicit FToolbarEditor(FEditorWindowVisibility& InVisibility)
		: WindowVisibility(InVisibility)
	{
	}

	virtual void InitializeEditor();
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor() ;

private:
	FEditorWindowVisibility& WindowVisibility;
};