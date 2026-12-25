#pragma once
#include "DetailsEditor.h"

class FOutsideDetailsEditor :public FDetailsEditor
{
	typedef FDetailsEditor Super;
public:
	explicit FOutsideDetailsEditor(bool& InOpen);
public:
	virtual void InitializeEditor();
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();

private:
	bool& bOpen;
};
