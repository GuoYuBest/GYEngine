#pragma once
#include "../../Core/Engine.h"
#include "InputType.h"

DEFINITION_MULTICAST_SINGLE_DELEGATE(FCaptureOnMousesDelegate, void, int, int);
DEFINITION_MULTICAST_SINGLE_DELEGATE(FCaptureOnMousesWheelsDelegate, void, int, int, float);
DEFINITION_MULTICAST_SINGLE_DELEGATE(FViewportShortcutDelegate, void, const FInputKey&);

extern FCaptureOnMousesWheelsDelegate MousesWheelsDelegate;
extern FCaptureOnMousesDelegate LMouseUpDelegate;
extern FCaptureOnMousesDelegate LMouseDownDelegate;
extern FCaptureOnMousesDelegate MouseDownDelegate;
extern FCaptureOnMousesDelegate MouseUpDelegate;
extern FCaptureOnMousesDelegate MouseMoveDelegate;
extern FCaptureOnMousesDelegate OnResetSizeDelegate;
extern FViewportShortcutDelegate ViewportShortcutDelegate;

struct FInputKeyFrame;

namespace ViewportInput
{
	bool IsKeyDown(UINT InKey);
	FInputKeyFrame ConsumeKeyFrame();
	bool CanUseKeyboardShortcuts();
}
