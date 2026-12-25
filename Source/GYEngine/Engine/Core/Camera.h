#pragma once
#include "Viewport/ClientViewport.h"
#include "CodeReflection/CodeReflectionMacroTag.h"
#include "../Interface/DirectXDeviceInterfece.h"
#include "../Component/TimelineComponent.h"
#include "Camera.CodeReflection.h"

struct FInputKey;
class CInputComponent;

class GCamera :public GClientViewport,public IDirectXDeviceInterfece
{
	CODEREFLECTION()

	CVARIABLE()
	CInputComponent* InputComponent;
public:
	GCamera();

	void OnInitialize() override;
	void Tick(float DeltaTime) override;
	virtual void OnClickedScreen(int X, int Y);

	FORCEINLINE CInputComponent* GetInputComponent() { return InputComponent; }

private:
	void HandleKeyboardInput(const FInputKey& InputKey);
	void OnRightMouseButtonDown(int X, int Y);
	void OnRightMouseButtonUp(int X, int Y);
	void OnMouseMove(int X, int Y);
	void UpdateMovement(float DeltaTime);
	void FocusSelectedObject(float InTime, float DeltaTime);

	POINT LastMousePosition{};
	bool bRightMouseDown = false;
	FTimeline FocusTimeline;
};
