#include "Camera.h"
#include "../Actor/CameraActor.h"
#include "../Component/Input/Input.h"
#include "../Component/InputComponent.h"
#include "../Config/EngineRenderConfig.h"
#include "../Math/EngineMath.h"
#include "../Core/Construction/MacroConstruction.h"
#include "CoreMacro.h"

#include <algorithm>
#include <cmath>

#if EDITOR_ENGINE
#include "../../Common/OperationHandleSelectManage.h"
#include "../Library/RaycastSystemLibrary.h"
#include "../Platform/Windows/WindowsEngine.h"

extern CMeshComponent* SelectAxisComponent;
extern GActorObject* SelectedObject;
#endif

namespace
{
	constexpr float MouseSensitivityDegreesPerPixel = 0.2f;
	constexpr float MaximumPitchDegrees = 85.f;
	constexpr float MoveSpeedUnitsPerSecond = 10.f;
#if EDITOR_ENGINE
	constexpr float FocusDurationSeconds = 0.4f;
#endif
}

GCamera::GCamera()
	:Super()
{
	BUILD_OBJECT_PARAMETERS(, this);
	InputComponent = CreateObject<CInputComponent>(Param, new CInputComponent());
}

void GCamera::OnInitialize()
{
	const auto* RenderConfig = FEngineRenderConfig::GetRenderConfig();
	const float AspectRatio = static_cast<float>(RenderConfig->ClientWidth) / RenderConfig->ClientHeight;
	SetFrustum(GetFOV(), AspectRatio, 1.f, 10000.f);
	if (bFixedGameplayView)
	{
		return;
	}

#if EDITOR_ENGINE
	if (const auto* Engine = GetEngine(); Engine && !Engine->IsPlaying() && GetEditorEngine())
	{
		InputComponent->CaptureKeyboardInforDelegate.Bind(this, &GCamera::HandleKeyboardInput);
		InputComponent->OnLMouseButtonDownDelegate.Bind(this, &GCamera::OnClickedScreen);
	}
#endif
	InputComponent->OnMouseButtonDownDelegate.Bind(this, &GCamera::OnRightMouseButtonDown);
	InputComponent->OnMouseButtonUpDelegate.Bind(this, &GCamera::OnRightMouseButtonUp);
	InputComponent->OnMouseMoveDelegate.Bind(this, &GCamera::OnMouseMove);
}

void GCamera::OnResize(int Width, int Height)
{
	GClientViewport::OnResize(Width, Height);
	if (Width > 0 && Height > 0)
	{
		SetFrustum(GetFOV(), static_cast<float>(Width) / Height, GetNear(), GetFar());
	}
}

void GCamera::SetGameplayView(GCameraActor& SceneCamera)
{
	bFixedGameplayView = true;
	bRightMouseDown = false;
	SetPosition(SceneCamera.GetPosition());
	GetForwardVector() = SceneCamera.GetForwardVector();
	GetRightVector() = SceneCamera.GetRightVector();
	GetUPVector() = SceneCamera.GetUPVector();
	SetFrustum(XMConvertToRadians(SceneCamera.GetFieldOfViewDegrees()), GetAspect(), 1.f, 10000.f);
	BuildViewMatrix(0.f);
}

bool GCamera::UpdateGameplayFollow(GCameraActor& SceneCamera, const XMFLOAT3& Target, float DeltaSeconds, bool bSnap)
{
	const auto& Settings = SceneCamera.GetFollowSettings();
	if (!std::isfinite(Settings.Smoothing) || Settings.Smoothing < 0.f ||
		!std::isfinite(DeltaSeconds) || DeltaSeconds < 0.f)
	{
		return false;
	}
	const XMFLOAT3 Desired{ Target.x + Settings.Offset.x, Target.y + Settings.Offset.y, Target.z + Settings.Offset.z };
	if (!std::isfinite(Desired.x) || !std::isfinite(Desired.y) || !std::isfinite(Desired.z))
	{
		return false;
	}

	const auto Current = GetPosition();
	const double Weight = bSnap || Settings.Smoothing == 0.f ? 1. :
		-std::expm1(-static_cast<double>(Settings.Smoothing) * DeltaSeconds);
	const auto Blend = [Weight](float From, float To)
	{
		return static_cast<float>((1. - Weight) * From + Weight * To);
	};
	const XMFLOAT3 Position{ Blend(Current.x, Desired.x), Blend(Current.y, Desired.y), Blend(Current.z, Desired.z) };
	SetPosition(Position);

	const double X = static_cast<double>(Target.x) - Position.x;
	const double Y = static_cast<double>(Target.y) - Position.y;
	const double Z = static_cast<double>(Target.z) - Position.z;
	const double Length = std::hypot(X, Y, Z);
	if (Length > .0001 && (Settings.Offset.x != 0.f || Settings.Offset.y != 0.f || Settings.Offset.z != 0.f))
	{
		const fvector_3d Forward(static_cast<float>(X / Length), static_cast<float>(Y / Length),
			static_cast<float>(Z / Length));
		const auto Up = std::abs(Y / Length) > .9999 ? fvector_3d(0.f, 0.f, 1.f) : fvector_3d(0.f, 1.f, 0.f);
		FaceTarget(fvector_3d(0.f, 0.f, 0.f), Forward, Up);
	}
	else
	{
		GetForwardVector() = SceneCamera.GetForwardVector();
		GetRightVector() = SceneCamera.GetRightVector();
		GetUPVector() = SceneCamera.GetUPVector();
	}
	BuildViewMatrix(0.f);
	return true;
}

void GCamera::Tick(float DeltaTime)
{
	if (bRightMouseDown)
	{
		UpdateMovement(DeltaTime);
	}

#if EDITOR_ENGINE
	// guoyu: 视口失去快捷键焦点时，让聚焦时间轴到期并释放回调。
	FocusTimeline.Tick(ViewportInput::CanUseKeyboardShortcuts() ? DeltaTime : FocusDurationSeconds);
#endif
	Super::Tick(DeltaTime);
}

#if EDITOR_ENGINE
void GCamera::HandleKeyboardInput(const FInputKey& InputKey)
{
	if (InputKey.KeyName == "F" && SelectedObject && !bRightMouseDown)
	{
		FocusTimeline.Tick(FocusDurationSeconds);
		FTimelineDelegate TimelineDelegate;
		TimelineDelegate.Bind(this, &GCamera::FocusSelectedObject);
		FocusTimeline.BindTimeLineEvent(FocusDurationSeconds, TimelineDelegate);
	}
}

#endif

void GCamera::OnRightMouseButtonDown(int X, int Y)
{
#if EDITOR_ENGINE
	FocusTimeline.Tick(FocusDurationSeconds);
#endif
	LastMousePosition = { X, Y };
	bRightMouseDown = true;
}

void GCamera::OnRightMouseButtonUp(int, int)
{
	bRightMouseDown = false;
}

void GCamera::OnMouseMove(int X, int Y)
{
	if (!bRightMouseDown)
	{
		return;
	}

	const LONG DeltaX = X - LastMousePosition.x;
	const LONG DeltaY = Y - LastMousePosition.y;
	LastMousePosition = { X, Y };
	if (DeltaX == 0 && DeltaY == 0)
	{
		return;
	}

	// guoyu: 从当前朝向接续聚焦后的视角，围绕世界 Y 轴偏航，并保持地平线水平。
	const XMFLOAT3& Forward = GetForwardVector();
	const float YawDegrees = XMConvertToDegrees(std::atan2(Forward.x, Forward.z))
		+ DeltaX * MouseSensitivityDegreesPerPixel;
	const float PitchDegrees = std::clamp(
		XMConvertToDegrees(std::atan2(-Forward.y, std::hypot(Forward.x, Forward.z)))
		+ DeltaY * MouseSensitivityDegreesPerPixel, -MaximumPitchDegrees, MaximumPitchDegrees);

	SetRotation(frotator(PitchDegrees, YawDegrees, 0.f));
	SetDirty(true);
}

void GCamera::UpdateMovement(float DeltaTime)
{
	const float ForwardInput = static_cast<float>(ViewportInput::IsKeyDown('W'))
		- static_cast<float>(ViewportInput::IsKeyDown('S'));
	const float RightInput = static_cast<float>(ViewportInput::IsKeyDown('D'))
		- static_cast<float>(ViewportInput::IsKeyDown('A'));
	if (ForwardInput == 0.f && RightInput == 0.f)
	{
		return;
	}

	// guoyu: 合成两个方向后再归一化，让斜向移动与直行速度一致，并按秒计算位移。
	const XMVECTOR Forward = XMLoadFloat3(&GetForwardVector());
	const XMVECTOR Right = XMLoadFloat3(&GetRightVector());
	const XMVECTOR Direction = XMVector3Normalize(Forward * ForwardInput + Right * RightInput);
	const XMVECTOR Position = XMLoadFloat3(&GetPosition());
	XMFLOAT3 NewPosition;
	XMStoreFloat3(&NewPosition, Position + Direction * (MoveSpeedUnitsPerSecond * DeltaTime));
	SetPosition(NewPosition);
	SetDirty(true);
}

#if EDITOR_ENGINE
void GCamera::OnClickedScreen(int X, int Y)
{
	const auto* Engine = GetEngine();
	if (!Engine || Engine->IsPlaying() || (SelectedObject && SelectAxisComponent))
	{
		return;
	}

	FCollisionResult Hit;
	FRaycastSystemLibrary::RaycastFromScreen(GetWorld(), X, Y, Hit);
	GActorObject* Actor = Hit.bHit ? Hit.Actor : nullptr;
	auto* Selection = FOperationHandleSelectManage::Get();
	if ((GetKeyState(VK_CONTROL) & 0x8000) != 0)
	{
		if (Actor)
		{
			Selection->ToggleSelectedActor(Actor);
		}
	}
	else
	{
		Selection->SetSelectedActor(Actor);
	}
	if (Actor && Selection->IsActorSelected(Actor))
	{
		Engine_Log("Selected scene actor: %s", Actor->GetName().c_str());
	}
}

void GCamera::FocusSelectedObject(float InTime, float DeltaTime)
{
	if (!SelectedObject)
	{
		return;
	}

	BoundingBox SelectAABB;
	SelectedObject->GetBoundingBox(SelectAABB);
	const float ObjectRadius = EngineMath::ToVector3d(SelectAABB.Extents).len();
	const float FocusDistance = (ObjectRadius + 5.f) / std::tan(GetFOV() / 2.f);

	const fvector_3d CameraPosition = EngineMath::ToVector3d(GetPosition());
	const fvector_3d TargetPosition = EngineMath::ToVector3d(SelectedObject->GetPosition());
	fvector_3d TowardTarget = TargetPosition - CameraPosition;
	if (TowardTarget.len() > 0.f)
	{
		TowardTarget.normalize();
	}
	else
	{
		TowardTarget = EngineMath::ToVector3d(GetForwardVector());
	}

	const fvector_3d EndPosition = TargetPosition - TowardTarget * FocusDistance;
	const float PositionBlend = std::clamp(DeltaTime * 2.f / InTime, 0.f, 1.f);
	SetPosition(EngineMath::ToFloat3(EngineMath::Lerp(CameraPosition, EndPosition, PositionBlend)));

	// guoyu: 目标位于正上方或正下方时，沿当前右方向确定聚焦朝向。
	const fvector_3d WorldUp(0.f, 1.f, 0.f);
	const fvector_3d FocusUp = std::abs(TowardTarget.y) < 1.f
		? WorldUp : fvector_3d::cross_product(TowardTarget, EngineMath::ToVector3d(GetRightVector()));
	const fquat TargetRotation = EngineMath::BuildQuat(TowardTarget, FocusUp);
	const float RotationBlend = std::clamp(DeltaTime * 4.f / InTime, 0.f, 1.f);
	SetRotationQuat(fquat::lerp(GetRotationQuat(), TargetRotation, RotationBlend));
	SetDirty(true);
}
#endif
