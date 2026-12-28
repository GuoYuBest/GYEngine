#pragma once
#include "../../Core/Engine.h"

void ResetViewportInputForLevelSwitch(HWND Window);
LRESULT CALLBACK EngineWindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
