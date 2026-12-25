#include "Camera.h"
#include "../Component/Input/Input.h"
#include "../Component/InputComponent.h"
#include "../Config/EngineRenderConfig.h"
#include "../Library/RaycastSystemLibrary.h"
#include "../Rendering/Core/DirectX/RenderingPipeline/RenderLayer/RenderLayerManage.h"
#include "../Component/Mesh/Core/MeshComponentType.h"
#include "../Math/EngineMath.h"
#include "../Core/Construction/MacroConstruction.h"
#include "CoreMacro.h"

#include <algorithm>
#include <cmath>

#if EDITOR_ENGINE
#include "../../Common/OperationHandleSelectManage.h"
#endif

extern CMeshComponent* SelectAxisComponent;
extern GActorObject* SelectedObject;

namespace
{
	constexpr float MouseSensitivityDegreesPerPixel = 0.2f;
	constexpr float MaximumPitchDegrees = 85.f;
	constexpr float MoveSpeedUnitsPerSecond = 10.f;
	constexpr float FocusDurationSeconds = 0.4f;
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
	SetFrustum(0.25f * XM_PI, AspectRatio, 1.f, 10000.f);

	InputComponent->CaptureKeyboardInforDelegate.Bind(this, &GCamera::HandleKeyboardInput);
	InputComponent->OnLMouseButtonDownDelegate.Bind(this, &GCamera::OnClickedScreen);
	InputComponent->OnMouseButtonDownDelegate.Bind(this, &GCamera::OnRightMouseButtonDown);
	InputComponent->OnMouseButtonUpDelegate.Bind(this, &GCamera::OnRightMouseButtonUp);
	InputComponent->OnMouseMoveDelegate.Bind(this, &GCamera::OnMouseMove);
}

void GCamera::Tick(float DeltaTime)
{
	if (bRightMouseDown)
	{
		UpdateMovement(DeltaTime);
	}

	// guoyu: 视口失去快捷键焦点时，让聚焦时间轴到期并释放回调。
	FocusTimeline.Tick(ViewportInput::CanUseKeyboardShortcuts() ? DeltaTime : FocusDurationSeconds);
	Super::Tick(DeltaTime);
}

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

void GCamera::OnRightMouseButtonDown(int X, int Y)
{
	// guoyu: 每次接管右键视角都从按下位置开始，并结束之前的聚焦动画。
	FocusTimeline.Tick(FocusDurationSeconds);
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

void GCamera::OnClickedScreen(int X, int Y)
{
#if EDITOR_ENGINE
	if (!SelectAxisComponent)
	{
		FCollisionResult CollisionResult;
		FRaycastSystemLibrary::RaycastFromScreen(GetWorld(), X, Y, CollisionResult);

		if (CollisionResult.bHit)
		{
			Engine_Log("Clicked successfully.[time]=%f", CollisionResult.Time);
			if (FRenderLayerManage* InLayer = GetRenderLayerManage())
			{
				InLayer->HighlightDisplayObject(CollisionResult.RenderingData);
			}

			FOperationHandleSelectManage::Get()->SetSelectedActor(CollisionResult.Actor);
			FOperationHandleSelectManage::Get()->ShowSelectedOperationHandle();
		}
		else
		{
			if (FRenderLayerManage* InLayer = GetRenderLayerManage())
			{
				InLayer->Clear(EMeshRenderLayerType::RENDERLAYER_SELECT);
			}

			FOperationHandleSelectManage::Get()->SetSelectedActor(nullptr);
			FOperationHandleSelectManage::Get()->HideSelectedOperationHandle();
		}
	}
#endif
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
