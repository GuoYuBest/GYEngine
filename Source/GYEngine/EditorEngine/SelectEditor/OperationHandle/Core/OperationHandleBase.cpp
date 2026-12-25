#include "OperationHandleBase.h"
#include "../../../../Engine/Component/Mesh/Core/MeshComponentType.h"
#include "../../../../Engine/Component/Mesh/CustomMeshComponent.h"
#include "../../../../Engine/Mesh/Core/Material/Material.h"
#include "../../../../Engine/Component/InputComponent.h"
#include "../../../../Engine/Library/RaycastSystemLibrary.h"
#include "../../../../Engine/Core/World.h"
#include "../../../../Engine/Core/Camera.h"
#include "../../../../Engine/Math/EngineMath.h"
#include "../../../../Common/OperationHandleSelectManage.h"
#include "../../../../Engine/Core/Construction/MacroConstruction.h"

extern CMeshComponent* SelectAxisComponent;
extern GActorObject* SelectedObject;
extern bool bOperationHandleSelect;

GOperationHandleBase::GOperationHandleBase()
{
	bPressRightMouse = false;
	FixedZoom = 30.f;

	BUILD_OBJECT_PARAMETERS(Type,this);

	InputComponent = CreateObject<CInputComponent>(ParamType, new CInputComponent());
	XAxisComponent = ConstructionObject<CCustomMeshComponent>(ParamType);
	YAxisComponent = ConstructionObject<CCustomMeshComponent>(ParamType);
	ZAxisComponent = ConstructionObject<CCustomMeshComponent>(ParamType);
	AxisComponent = ConstructionObject<CCustomMeshComponent>(ParamType);

	SetMeshRenderLayerType(EMeshRenderLayerType::RENDERLAYER_OPERATION_HANDLE);
}

void GOperationHandleBase::SetMeshRenderLayerType(EMeshRenderLayerType InRenderLayerType)
{
	XAxisComponent->SetMeshRenderLayerType(InRenderLayerType);
	YAxisComponent->SetMeshRenderLayerType(InRenderLayerType);
	ZAxisComponent->SetMeshRenderLayerType(InRenderLayerType);
	AxisComponent->SetMeshRenderLayerType(InRenderLayerType);
}

void GOperationHandleBase::SetPosition(const XMFLOAT3& InNewPosition)
{
	Super::SetPosition(InNewPosition);

	XAxisComponent->SetPosition(InNewPosition);
	YAxisComponent->SetPosition(InNewPosition);
	ZAxisComponent->SetPosition(InNewPosition);
	AxisComponent->SetPosition(InNewPosition);
}

void GOperationHandleBase::SetScale(const fvector_3d& InNewScale)
{
	Super::SetScale(InNewScale);
	
	if (InNewScale >= fvector_3d(0.5f))
	{
		if (XAxisComponent && YAxisComponent && ZAxisComponent)
		{
			XAxisComponent->SetScale(InNewScale);
			YAxisComponent->SetScale(InNewScale);
			ZAxisComponent->SetScale(InNewScale);
			AxisComponent->SetScale(InNewScale);
		}
	}
}

GOperationHandleBase::ESelectAxisType GOperationHandleBase::GetSelectedAxis()
{
	if (SelectAxisComponent)
	{
		if (SelectAxisComponent == XAxisComponent)
		{
			return GOperationHandleBase::ESelectAxisType::SELECTAXIS_X;
		}
		else if (SelectAxisComponent == YAxisComponent)
		{
			return GOperationHandleBase::ESelectAxisType::SELECTAXIS_Y;
		}
		else if (SelectAxisComponent == ZAxisComponent)
		{
			return GOperationHandleBase::ESelectAxisType::SELECTAXIS_Z;
		}
		else if (SelectAxisComponent == AxisComponent)
		{
			return GOperationHandleBase::ESelectAxisType::SELECTAXIS_ANY;
		}
	}

	return GOperationHandleBase::ESelectAxisType::SELECTAXIS_NONE;
}

void GOperationHandleBase::ResetVisible(CCustomMeshComponent* InAxisComponent, bool bVisible)
{
	SetVisible(!bVisible);

	InAxisComponent->SetVisible(bVisible);
}

void GOperationHandleBase::ResetVisible()
{
	SetVisible(true);
}

void GOperationHandleBase::ResetColor()
{
	ResetColor(XAxisComponent, fvector_4d(1.f, 0.f, 0.f, 1.f));//红色
	ResetColor(YAxisComponent, fvector_4d(0.f, 1.f, 0.f, 1.f));//绿色
	ResetColor(ZAxisComponent, fvector_4d(0.f, 0.f, 1.f, 1.f));//蓝色
	ResetColor(AxisComponent, fvector_4d(0.f, 1.f, 1.f, 1.f)); //绿 + 蓝
}

void GOperationHandleBase::ResetColor(CCustomMeshComponent* InAxisComponent, const fvector_4d& InColor)
{
	if (InAxisComponent)
	{
		if (CMaterial* InMaterial = (*InAxisComponent->GetMaterials())[0])
		{
			InMaterial->SetBaseColor(InColor);
		}
	}
}

void GOperationHandleBase::OnInitialize()
{
	Super::OnInitialize();

	InputComponent->CaptureKeyboardInforDelegate.Bind(this, &GOperationHandleBase::OnKeyboardInput);
	InputComponent->OnMouseMoveDelegate.Bind(this, &GOperationHandleBase::OnMouseMove);
	InputComponent->OnLMouseButtonDownDelegate.Bind(this, &GOperationHandleBase::OnLeftMouseButtonDown);
	InputComponent->OnLMouseButtonUpDelegate.Bind(this, &GOperationHandleBase::OnLeftMouseButtonUp);
	InputComponent->OnMouseButtonDownDelegate.Bind(this, &GOperationHandleBase::OnRightMouseButtonDown);
	InputComponent->OnMouseButtonUpDelegate.Bind(this, &GOperationHandleBase::OnRightMouseButtonUp);

	SetVisible(false);
}

void GOperationHandleBase::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (GetWorld())
	{
		if (GetWorld()->GetCamera())
		{
			fvector_3d New3Value = EngineMath::ToVector3d(GetWorld()->GetCamera()->GetPosition()) - EngineMath::ToVector3d(GetPosition());
			fvector_3d Scale = New3Value.len() / FixedZoom;

			SetScale(Scale);
		}
	}
}

void GOperationHandleBase::SetVisible(bool bNewVisible)
{
	XAxisComponent->SetVisible(bNewVisible);
	YAxisComponent->SetVisible(bNewVisible);
	ZAxisComponent->SetVisible(bNewVisible);
	AxisComponent->SetVisible(bNewVisible);
}

fvector_3d GOperationHandleBase::AnyAxis(
	const fvector_3d& InRayWorldOriginPoint,
	const fvector_3d& InRayWorldDirection,
	const fvector_3d& InActorWorldOriginPoint)
{
	return fvector_3d(0.f);
}

fvector_3d GOperationHandleBase::GetSelectedObjectDirection(
	const fvector_3d& WorldOriginPoint,
	const fvector_3d& WorldDirection,
	const fvector_3d& ActorWorldPosition)
{
	fvector_3d ActorWorldDir;
	GOperationHandleBase::ESelectAxisType AxisType = GetSelectedAxis();

	if (true)
	{
		//按世界方向
		switch (AxisType)
		{
		case GOperationHandleBase::SELECTAXIS_X:
			ActorWorldDir = fvector_3d(1.f, 0.f, 0.f);
			break;
		case GOperationHandleBase::SELECTAXIS_Y:
			ActorWorldDir = fvector_3d(0.f, 1.f, 0.f);
			break;
		case GOperationHandleBase::SELECTAXIS_Z:
			ActorWorldDir = fvector_3d(0.f, 0.f, 1.f);
			break;
		case GOperationHandleBase::SELECTAXIS_ANY:
			ActorWorldDir = AnyAxis(
				WorldOriginPoint,
				WorldDirection,
				ActorWorldPosition);
			break;
		}
	}
	else
	{
		//按对象方向
		switch (AxisType)
		{
		case GOperationHandleBase::SELECTAXIS_X:
			ActorWorldDir = EngineMath::ToVector3d(SelectedObject->GetRightVector());
			break;
		case GOperationHandleBase::SELECTAXIS_Y:
			ActorWorldDir = EngineMath::ToVector3d(SelectedObject->GetUPVector());
			break;
		case GOperationHandleBase::SELECTAXIS_Z:
			ActorWorldDir = EngineMath::ToVector3d(SelectedObject->GetForwardVector());
			break;
		case GOperationHandleBase::SELECTAXIS_ANY:
			ActorWorldDir = AnyAxis(
				WorldOriginPoint,
				WorldDirection,
				ActorWorldPosition);
			break;
		}
	}

	return ActorWorldDir;
}

void GOperationHandleBase::OnMouseMove(int X, int Y)
{
	// guoyu:右键由相机接管时暂停手柄悬停检测。
	if (!bPressRightMouse)
	{
		if (IsSelectedOperationHandle())
		{
			if (!bOperationHandleSelect)
			{
				FCollisionResult CollisionResult;
				FRaycastSystemLibrary::RaycastObjectsFromScreen(
					GetWorld(),
					this,
					IgnoreComponents,
					X, Y,
					CollisionResult);

				ResetColor();

				if (CollisionResult.bHit)
				{
					CCustomMeshComponent* SelectCustomMeshComponent = dynamic_cast<CCustomMeshComponent*>(CollisionResult.Component);

					SelectAxisComponent = SelectCustomMeshComponent;
					ResetColor(SelectCustomMeshComponent, fvector_4d(1.f, 1.f, 0.f, 1.f));
				}
				else
				{
					SelectAxisComponent = nullptr;

					if (!SelectedObject)
					{
						SetVisible(false);
					}
				}
			}
		}
	}
}

void GOperationHandleBase::OnLeftMouseButtonDown(int X, int Y)
{

}

void GOperationHandleBase::OnLeftMouseButtonUp(int X, int Y)
{

}

void GOperationHandleBase::OnRightMouseButtonDown(int X, int Y)
{
	bPressRightMouse = true;
	// guoyu:相机开始转向时清除原视角下的手柄命中和高亮。
	SelectAxisComponent = nullptr;
	if (IsSelectedOperationHandle())
	{
		ResetColor();
	}
}

void GOperationHandleBase::OnRightMouseButtonUp(int X, int Y)
{
	bPressRightMouse = false;
}

void GOperationHandleBase::OnKeyboardInput(const FInputKey& InKey)
{
}

// guoyu:将屏幕坐标转换为世界空间射线，求拖拽轴上的参数。调用方约定以 -1 表示计算失败。
float GOperationHandleBase::ComputeDragAxisParameter(
	int X, int Y,
	fvector_3d& ActorWorldPosition,
	fvector_3d& ActorWorldDir)
{
	if (!SelectedObject)
	{
		return -1;
	}

	GOperationHandleBase::ESelectAxisType AxisType = GetSelectedAxis();
	if (AxisType != GOperationHandleBase::ESelectAxisType::SELECTAXIS_NONE)
	{
		XMVECTOR ViewOriginPoint;
		XMVECTOR ViewDirection;
		XMMATRIX ViewInverseMatrix;
		if (FRaycastSystemLibrary::GetRaycastByScreenParam(
			GetWorld(),
			fvector_2id(X, Y),
			ViewOriginPoint,
			ViewDirection,
			ViewInverseMatrix))
		{
			XMVECTOR CTORWorldOriginPoint = XMVector3TransformCoord(ViewOriginPoint, ViewInverseMatrix);
			XMVECTOR CTORWorldDirection = XMVector3TransformNormal(ViewDirection, ViewInverseMatrix);

			XMFLOAT3 WorldOriginPointLOAT3;
			XMFLOAT3 WorldDirectionLOAT3;
			XMStoreFloat3(&WorldOriginPointLOAT3, CTORWorldOriginPoint);
			XMStoreFloat3(&WorldDirectionLOAT3, CTORWorldDirection);

			//射线的方向和位置(世界)
			fvector_3d WorldOriginPoint = EngineMath::ToVector3d(WorldOriginPointLOAT3);
			fvector_3d WorldDirection = EngineMath::ToVector3d(WorldDirectionLOAT3);

			WorldDirection.normalize();

			ActorWorldPosition = EngineMath::ToVector3d(SelectedObject->GetPosition());
			
			ActorWorldDir = GetSelectedObjectDirection(
				WorldOriginPoint,
				WorldDirection,
				ActorWorldPosition);

			fvector_3d V1xV2 = fvector_3d::cross_product(WorldDirection, ActorWorldDir);
			float Len = V1xV2.len();

			return (fvector_3d::dot(
				fvector_3d::cross_product(ActorWorldPosition - WorldOriginPoint, WorldDirection),
				V1xV2) / (Len * Len));
		}
	}

	return -1;
}

bool GOperationHandleBase::IsSelectedOperationHandle()
{
	return this == FOperationHandleSelectManage::Get()->GetSelectedOperationHandle();
}
