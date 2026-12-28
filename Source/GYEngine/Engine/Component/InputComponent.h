#pragma once
#include "Component/Component.h"
#include "Input/InputType.h"
#include "InputComponent.CodeReflection.h"
#include <optional>

DEFINITION_SIMPLE_SINGLE_DELEGATE(FCaptureKeyboardInforDelegate, void,const FInputKey& );
DEFINITION_SIMPLE_SINGLE_DELEGATE(FCaptureOnMouseDelegate, void,int,int);
DEFINITION_SIMPLE_SINGLE_DELEGATE(FCaptureOnMouseWheelDelegate, void, int, int,float);

class CInputComponent :public CComponent
{
	CODEREFLECTION()
public:
	CInputComponent(){}
	~CInputComponent() override;

	CVARIABLE(hello world)
	FCaptureKeyboardInforDelegate CaptureKeyboardInforDelegate;

	CVARIABLE(xxx, aaaa)
	FCaptureOnMouseDelegate OnLMouseButtonDownDelegate;

	CVARIABLE(xxx, aaaa)
	FCaptureOnMouseDelegate OnLMouseButtonUpDelegate;

	CVARIABLE(xxx,aaaa)
	FCaptureOnMouseDelegate OnMouseButtonDownDelegate;

	CVARIABLE(aaa,vvv)
	FCaptureOnMouseDelegate OnMouseButtonUpDelegate;

	CVARIABLE(xxx,www)
	FCaptureOnMouseDelegate OnMouseMoveDelegate;

	CVARIABLE(xxx, www)
	FCaptureOnMouseWheelDelegate OnMouseWheelDelegate;

public:
	virtual void OnInitialize();
	void OnShutdown() override;
#if EDITOR_ENGINE
	bool HasViewportBindings() const { return ViewportBindings.has_value(); }
#endif

	virtual void OnLeftMouseButtonDown(int X, int Y);
	virtual void OnLeftMouseButtonUp(int X, int Y);
	virtual void OnMouseButtonDown(int X, int Y);
	virtual void OnMouseButtonUp(int X, int Y);
	virtual void OnMouseMove(int X, int Y);
	virtual void OnMouseWheel(int X, int Y,float InDelta);

private:
	struct FViewportBindings
	{
		FDelegateHandle LeftMouseDown;
		FDelegateHandle LeftMouseUp;
		FDelegateHandle MouseDown;
		FDelegateHandle MouseUp;
		FDelegateHandle MouseMove;
		FDelegateHandle MouseWheel;
		FDelegateHandle Shortcut;
	};

	std::optional<FViewportBindings> ViewportBindings;
	void OnViewportShortcut(const FInputKey& InKey);
};

