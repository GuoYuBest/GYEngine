#include "InputComponent.h"
#include "Input/Input.h"

void CInputComponent::OnInitialize()
{
	LMouseDownDelegate.AddFunction(this, &CInputComponent::OnLeftMouseButtonDown);
	LMouseUpDelegate.AddFunction(this, &CInputComponent::OnLeftMouseButtonUp);

	MouseDownDelegate.AddFunction(this, &CInputComponent::OnMouseButtonDown);
	MouseUpDelegate.AddFunction(this, &CInputComponent::OnMouseButtonUp);

	MouseMoveDelegate.AddFunction(this, &CInputComponent::OnMouseMove);

	MousesWheelsDelegate.AddFunction(this, &CInputComponent::OnMouseWheel);
	ViewportShortcutDelegate.AddFunction(this, &CInputComponent::OnViewportShortcut);
}

void CInputComponent::OnViewportShortcut(const FInputKey& InKey)
{
	if (CaptureKeyboardInforDelegate.IsBound())
	{
		CaptureKeyboardInforDelegate.Execute(InKey);
	}
}

void CInputComponent::OnLeftMouseButtonDown(int X, int Y)
{
	if (OnLMouseButtonDownDelegate.IsBound())
	{
		OnLMouseButtonDownDelegate.Execute((int)X, (int)Y);
	}
}

void CInputComponent::OnLeftMouseButtonUp(int X, int Y)
{
	if (OnLMouseButtonUpDelegate.IsBound())
	{
		OnLMouseButtonUpDelegate.Execute((int)X, (int)Y);
	}
}

void CInputComponent::OnMouseButtonDown(int X, int Y)
{
	if (OnMouseButtonDownDelegate.IsBound())
	{
		OnMouseButtonDownDelegate.Execute((int)X,(int)Y);
	}
}

void CInputComponent::OnMouseButtonUp(int X, int Y)
{
	if (OnMouseButtonUpDelegate.IsBound())
	{
		OnMouseButtonUpDelegate.Execute((int)X, (int)Y);
	}
}

void CInputComponent::OnMouseMove(int X, int Y)
{
	if (OnMouseMoveDelegate.IsBound())
	{
		OnMouseMoveDelegate.Execute((int)X, (int)Y);
	}
}

void CInputComponent::OnMouseWheel(int X, int Y, float InDelta)
{
	if (OnMouseWheelDelegate.IsBound())
	{
		OnMouseWheelDelegate.Execute((int)X, (int)Y,(float)InDelta);
	}
}
