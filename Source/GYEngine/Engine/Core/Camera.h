#pragma once
#include "Viewport/ClientViewport.h"
#include "CodeReflection/CodeReflectionMacroTag.h"
#include "../Interface/DirectXDeviceInterfece.h"
#if EDITOR_ENGINE
#include "../Component/TimelineComponent.h"
#endif
#include "Camera.CodeReflection.h"

struct FInputKey;
class CInputComponent;
class GCameraActor;

class GCamera :public GClientViewport,public IDirectXDeviceInterfece
{
	CODEREFLECTION()

	CVARIABLE()
	CInputComponent* InputComponent;
public:
	GCamera();

	void OnInitialize() override;
	void Tick(float DeltaTime) override;
	void OnResize(int Width, int Height) override;
	void SetGameplayView(GCameraActor& SceneCamera);
	bool UpdateGameplayFollow(GCameraActor& SceneCamera, const DirectX::XMFLOAT3& Target, float DeltaSeconds, bool bSnap);
#if EDITOR_ENGINE
	virtual void OnClickedScreen(int X, int Y);
#endif

	FORCEINLINE CInputComponent* GetInputComponent() { return InputComponent; }

private:
#if EDITOR_ENGINE
	void HandleKeyboardInput(const FInputKey& InputKey);
	void FocusSelectedObject(float InTime, float DeltaTime);
	FTimeline FocusTimeline;
#endif
	void OnRightMouseButtonDown(int X, int Y);
	void OnRightMouseButtonUp(int X, int Y);
	void OnMouseMove(int X, int Y);
	void UpdateMovement(float DeltaTime);

	POINT LastMousePosition{};
	bool bRightMouseDown = false;
	bool bFixedGameplayView = false;
};
