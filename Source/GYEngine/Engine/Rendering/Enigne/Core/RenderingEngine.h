#pragma once 
#include "../../../Core/Engine.h"

class CRenderingEngine : public CEngine
{
public:
	void SetMainWindowHandle(HWND InWindowHandle);

protected:
	HWND MainWindowHandle = nullptr;
};