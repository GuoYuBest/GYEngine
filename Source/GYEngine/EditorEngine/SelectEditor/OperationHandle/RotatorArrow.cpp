#include "RotatorArrow.h"
#include "../../../Engine/Component/Mesh/CustomMeshComponent.h"
#include "../../../Engine/Core/Construction/MacroConstruction.h"
#include "../../../Engine/Library/RaycastSystemLibrary.h"
#include "../../../Common/OperationHandleSelectManage.h"
#include "../../../Engine/Core/World.h"
#include "../../../Engine/Core/Camera.h"
#include "../../../Engine/Component/Mesh/PlaneMeshComponent.h"
#include "../../../Engine/Mesh/Core/Material/Material.h"

extern GActorObject* SelectedObject;
extern bool bOperationHandleSelect;
extern CMeshComponent* SelectAxisComponent;

GRotatorArrow::GRotatorArrow()
	:Super()
{
	BUILD_OBJECT_PARAMETERS(Type, this);

	XPlaneComponent = ConstructionObject<CPlaneMeshComponent>(ParamType);
	YPlaneComponent = ConstructionObject<CPlaneMeshComponent>(ParamType);
	ZPlaneComponent = ConstructionObject<CPlaneMeshComponent>(ParamType);

	//射线检测中 希望这些组件不会被检测
	IgnoreComponents.push_back(XPlaneComponent);
	IgnoreComponents.push_back(YPlaneComponent);
	IgnoreComponents.push_back(ZPlaneComponent);

	//指定渲染层级
	XPlaneComponent->SetMeshRenderLayerType(EMeshRenderLayerType::RENDERLAYER_OPERATION_HANDLE_ROT_PLANE);
	YPlaneComponent->SetMeshRenderLayerType(EMeshRenderLayerType::RENDERLAYER_OPERATION_HANDLE_ROT_PLANE);
	ZPlaneComponent->SetMeshRenderLayerType(EMeshRenderLayerType::RENDERLAYER_OPERATION_HANDLE_ROT_PLANE);

	RotatorRatio = 0.f;
	LastT2Value = 0.f;
}

void GRotatorArrow::CreateMesh()
{
	string MeshPathX = FEnginePathHelper::ResolveAbsolutePath(
		FEnginePathHelper::GetEngineBuiltinContentPath() + "\\Handle\\RotateHandleX.fbx");

	string MeshPathY = FEnginePathHelper::ResolveAbsolutePath(
		FEnginePathHelper::GetEngineBuiltinContentPath() + "\\Handle\\RotateHandleY.fbx");

	string MeshPathZ = FEnginePathHelper::ResolveAbsolutePath(
		FEnginePathHelper::GetEngineBuiltinContentPath() + "\\Handle\\RotateHandleZ.fbx");

	FIEParam IEParam;
	IEParam.bOriginalCoordinate = false;

	//创建操作轴
	CREATE_RENDER_DATA_BY_COMPONENT(CCustomMeshComponent, XAxisComponent, MeshPathX,IEParam);
	CREATE_RENDER_DATA_BY_COMPONENT(CCustomMeshComponent, YAxisComponent, MeshPathY,IEParam);
	CREATE_RENDER_DATA_BY_COMPONENT(CCustomMeshComponent, ZAxisComponent, MeshPathZ,IEParam);
	CREATE_RENDER_DATA_BY_COMPONENT(CCustomMeshComponent, AxisComponent, MeshPathZ, IEParam);

	//显示CD面片
	CREATE_RENDER_DATA_BY_COMPONENT(CPlaneMeshComponent, XPlaneComponent, 5.2, 5.2, 2, 2);
	CREATE_RENDER_DATA_BY_COMPONENT(CPlaneMeshComponent, YPlaneComponent, 5.2, 5.2, 2, 2);
	CREATE_RENDER_DATA_BY_COMPONENT(CPlaneMeshComponent, ZPlaneComponent, 5.2, 5.2, 2, 2);

	AxisComponent->SetPickup(false);

	//相互垂直
	YPlaneComponent->SetRotation(fvector_3d(90.f, 0.f, 0.f));
	XPlaneComponent->SetRotation(fvector_3d(0.f, 00.f, 0.f));
	ZPlaneComponent->SetRotation(fvector_3d(0.f, 0.f, -90.f));

	//读取材质
	std::string PlaneComponentMaterial = "Rot_Handle_Plane";
	LoadPlaneComponentMaterial(YPlaneComponent,PlaneComponentMaterial);
	LoadPlaneComponentMaterial(XPlaneComponent,PlaneComponentMaterial);
	LoadPlaneComponentMaterial(ZPlaneComponent,PlaneComponentMaterial);

	ResetColor();
}

void GRotatorArrow::LoadPlaneComponentMaterial(CMeshComponent* InComponent, const std::string& InFilename)
{
	if (CMaterial* InMaterial = (*InComponent->GetMaterials())[0])
	{
		InMaterial->SetBaseColor(InFilename);
	}
}

void GRotatorArrow::SetCDValue(CMeshComponent* InComponent, float InValue)
{
	if (CMaterial* InMaterial = (*InComponent->GetMaterials())[0])
	{
		InMaterial->SetFloatParam(0, InValue);
	}
}

void GRotatorArrow::SetCDValue(float InValue)
{
	SetCDValue(YPlaneComponent, InValue);
	SetCDValue(ZPlaneComponent, InValue);
	SetCDValue(XPlaneComponent, InValue);
}

void GRotatorArrow::ResetCDValue()
{
	SetCDValue(0.f);
}

fvector_3d GRotatorArrow::GetSelectedObjectDirection(const fvector_3d& WorldOriginPoint, const fvector_3d& WorldDirection, const fvector_3d& ActorWorldPosition)
{
	fvector_3d ActorWorldDir;
	GOperationHandleBase::ESelectAxisType AxisType = GetSelectedAxis();

	if (true)
	{
		//按世界方向
		switch (AxisType)
		{
		case GOperationHandleBase::SELECTAXIS_X:
			ActorWorldDir = fvector_3d(0.f, 1.f, 0.f);
			break;
		case GOperationHandleBase::SELECTAXIS_Y:
			ActorWorldDir = fvector_3d(1.f, 0.f, 0.f);	
			break;
		case GOperationHandleBase::SELECTAXIS_Z:
			ActorWorldDir = fvector_3d(1.f, 0.f, 0.f);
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
			ActorWorldDir = EngineMath::ToVector3d(SelectedObject->GetUPVector());
			break;
		case GOperationHandleBase::SELECTAXIS_Y:
			ActorWorldDir = EngineMath::ToVector3d(SelectedObject->GetRightVector());	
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

void GRotatorArrow::SetScale(const fvector_3d& InNewScale)
{
	Super::SetScale(InNewScale);

	if (InNewScale >= fvector_3d(0.5f))
	{
		if (XAxisComponent && YAxisComponent && ZAxisComponent)
		{
			AxisComponent->SetScale(InNewScale * 1.4f);

			XPlaneComponent->SetScale(InNewScale);
			YPlaneComponent->SetScale(InNewScale);
			ZPlaneComponent->SetScale(InNewScale);
		}
	}
}

void GRotatorArrow::SetPosition(const XMFLOAT3& InNewPosition)
{
	Super::SetPosition(InNewPosition);

	XPlaneComponent->SetPosition(InNewPosition);
	YPlaneComponent->SetPosition(InNewPosition);
	ZPlaneComponent->SetPosition(InNewPosition);
}

void GRotatorArrow::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (IsSelectedOperationHandle())
	{
		XMMATRIX ArrowWorldInverseMatrix;
		EngineMath::BuildInverseMatrix(
			ArrowWorldInverseMatrix,
			GetPosition(),
			GetScale(),
			GetRightVector(),
			GetUPVector(),
			GetForwardVector());

		FXMVECTOR CameraPosition = XMLoadFloat3(&GetWorld()->GetCamera()->GetPosition());

		XMVECTOR OutLocalOriginPoint = XMVector3TransformCoord(CameraPosition, ArrowWorldInverseMatrix);

		XMFLOAT3 ViewPosition;
		XMStoreFloat3(&ViewPosition, OutLocalOriginPoint);

		Sample8CubeIndex = EngineMath::GetSample8CubeIndex(
			EngineMath::ToVector3d(ViewPosition));


		switch (Sample8CubeIndex)
		{
		case 0:
			YAxisComponent->SetRotation(frotator(0.f, 90.f, 0.f));//绿
			XAxisComponent->SetRotation(frotator(-90.f, 0, 0.f));//红色
			AxisComponent->SetRotation(frotator());
			ZAxisComponent->SetRotation(frotator());
			break;
		case 1:
			YAxisComponent->SetRotation(frotator(0.f, -180.f, 0.f));//绿
			XAxisComponent->SetRotation(frotator(-90.f, 0, 0.f));//红色
			AxisComponent->SetRotation(frotator(0.f, 0.f, -90.f));
			ZAxisComponent->SetRotation(frotator(0.f, 0.f, -90.f));
			break;
		case 2:
			YAxisComponent->SetRotation(frotator(0.f, -90.f, 0.f));
			XAxisComponent->SetRotation(frotator());
			AxisComponent->SetRotation(frotator(0.f, 0.f, -90.f));
			ZAxisComponent->SetRotation(frotator(0.f, 0.f, -90.f));
			break;
		case 3:
			YAxisComponent->SetRotation(frotator());//绿
			XAxisComponent->SetRotation(frotator());//红色
			AxisComponent->SetRotation(frotator());//青色
			ZAxisComponent->SetRotation(frotator());//蓝色
			break;
		case 4:
			YAxisComponent->SetRotation(frotator(0.f, 90.f, 0.f));//绿
			XAxisComponent->SetRotation(frotator(-180.f, 0, 0.f));//红色
			AxisComponent->SetRotation(frotator(0.f, 0.f, 90.f));//青色
			ZAxisComponent->SetRotation(frotator(0.f, 0.f, 90.f));//蓝色
			break;
		case 5:
			YAxisComponent->SetRotation(frotator(0.f, 180.f, 0.f));//绿
			XAxisComponent->SetRotation(frotator(-180.f, 0, 0.f));//红色
			AxisComponent->SetRotation(frotator(0.f, 0.f, -180.f));//青色
			ZAxisComponent->SetRotation(frotator(0.f, 0.f, -180.f));//蓝色
			break;
		case 6:
			YAxisComponent->SetRotation(frotator(0.f, 0.f, -180.f));//绿
			XAxisComponent->SetRotation(frotator(0.f, 0.f, 180.f));//红色
			AxisComponent->SetRotation(frotator(0.f, 0.f, -180.f));//青色
			ZAxisComponent->SetRotation(frotator(0.f, 0.f, -180.f));//蓝色
			break;
		case 7:
			YAxisComponent->SetRotation(frotator());//绿
			XAxisComponent->SetRotation(frotator(0.f, 0.f, 180.f));//红色
			AxisComponent->SetRotation(frotator(0.f, 0.f, 90.f));//青色
			ZAxisComponent->SetRotation(frotator(0.f, 0.f, 90.f));//蓝色
			break;
		}
	}
}

void GRotatorArrow::OnInitialize()
{
	Super::OnInitialize();


}

void GRotatorArrow::ResetVisible(CCustomMeshComponent* InAxisComponent, bool bVisible)
{
	Super::ResetVisible(InAxisComponent, bVisible);

	GOperationHandleBase::ESelectAxisType AxisHandle = GetSelectedAxis();
	switch (AxisHandle)
	{
	case GOperationHandleBase::SELECTAXIS_X:
		ZPlaneComponent->SetVisible(bVisible);
		break;
	case GOperationHandleBase::SELECTAXIS_Y:
		XPlaneComponent->SetVisible(bVisible);
		break;
	case GOperationHandleBase::SELECTAXIS_Z:
		YPlaneComponent->SetVisible(bVisible);
		break;
	case GOperationHandleBase::SELECTAXIS_ANY:
		break;
	}
}

void GRotatorArrow::ResetVisible()
{
	Super::ResetVisible();

	XPlaneComponent->SetVisible(false);
	YPlaneComponent->SetVisible(false);
	ZPlaneComponent->SetVisible(false);
}

void GRotatorArrow::SetVisible(bool bNewVisible)
{
	Super::SetVisible(bNewVisible);

	XPlaneComponent->SetVisible(false);
	YPlaneComponent->SetVisible(false);
	ZPlaneComponent->SetVisible(false);
}

float GRotatorArrow::GetSymbol(float InValueOffset, bool bFlip)
{
	if (InValueOffset < 0.f)
	{
		return bFlip ? -1 : 1;
	}
	else if (InValueOffset > 0.f)
	{
		return bFlip ? 1 : -1;
	}

	return 0.f;
}

float GRotatorArrow::GetSymbolByCubeIndex(float InValueOffset)
{
	float Symbol = 1.f;
	GOperationHandleBase::ESelectAxisType AxisType = GetSelectedAxis();

	switch (Sample8CubeIndex)
	{	
		case 0:
		case 1:
		{
			switch (AxisType)
			{
			case GOperationHandleBase::SELECTAXIS_X:
				Symbol = GetSymbol(InValueOffset);
				break;
			case GOperationHandleBase::SELECTAXIS_Y:
				Symbol = GetSymbol(InValueOffset, true);
				break;
			case GOperationHandleBase::SELECTAXIS_Z:
				Symbol = GetSymbol(InValueOffset);
				break;
			case GOperationHandleBase::SELECTAXIS_ANY:
				break;
			}
			break;
		}
		case 2:
		case 3:
		{
			switch (AxisType)
			{
			case GOperationHandleBase::SELECTAXIS_X:
				Symbol = GetSymbol(InValueOffset, true);
				break;
			case GOperationHandleBase::SELECTAXIS_Y:
				Symbol = GetSymbol(InValueOffset);
				break;
			case GOperationHandleBase::SELECTAXIS_Z:
				Symbol = GetSymbol(InValueOffset);
				break;
			case GOperationHandleBase::SELECTAXIS_ANY:
				break;
			}
			break;
		}
		case 4:
		case 5:
		{
			switch (AxisType)
			{
			case GOperationHandleBase::SELECTAXIS_X:
				Symbol = GetSymbol(InValueOffset);
				break;
			case GOperationHandleBase::SELECTAXIS_Y:
				Symbol = GetSymbol(InValueOffset, true);
				break;
			case GOperationHandleBase::SELECTAXIS_Z:
				Symbol = GetSymbol(InValueOffset, true);
				break;
			case GOperationHandleBase::SELECTAXIS_ANY:
				break;
			}
			break;
		}
		case 6:
		case 7:
		{
			switch (AxisType)
			{
			case GOperationHandleBase::SELECTAXIS_X:
				Symbol = GetSymbol(InValueOffset, true);
				break;
			case GOperationHandleBase::SELECTAXIS_Y:
				Symbol = GetSymbol(InValueOffset);
				break;
			case GOperationHandleBase::SELECTAXIS_Z:
				Symbol = GetSymbol(InValueOffset, true);
				break;
			case GOperationHandleBase::SELECTAXIS_ANY:
				break;
			}
			break;
		}

	}

	return Symbol;
}

float GRotatorArrow::GetSymbolMaterialByCubeIndex(float InValueOffset)
{
	float Symbol = 1.f;
	GOperationHandleBase::ESelectAxisType AxisType = GetSelectedAxis();

	switch (Sample8CubeIndex)
	{	
		case 2:
		case 3:
		{
			switch (AxisType)
			{
			case GOperationHandleBase::SELECTAXIS_X:
				Symbol = -1.f;
				break;
			case GOperationHandleBase::SELECTAXIS_Y:
				Symbol = -1.f;
				break;
			}
			break;
		}
		case 4:
		case 5:
		{
			switch (AxisType)
			{
			case GOperationHandleBase::SELECTAXIS_Z:
				Symbol = -1.f;
				break;
			}
			break;
		}
		case 6:
		case 7:
		{
			switch (AxisType)
			{
			case GOperationHandleBase::SELECTAXIS_X:
				Symbol = -1.f;
				break;
			case GOperationHandleBase::SELECTAXIS_Y:
				Symbol = -1.f;
				break;
			case GOperationHandleBase::SELECTAXIS_Z:
				Symbol = -1.f;
				break;
			}

			break;
		}

	}

	return Symbol;
}

void GRotatorArrow::OnMouseMove(int X, int Y)
{
	Super::OnMouseMove(X, Y);

	if (IsSelectedOperationHandle())
	{
		if (SelectedObject)
		{
			if (bOperationHandleSelect)
			{
				fvector_3d ActorWorldPosition;
				fvector_3d ActorWorldDir;
				float T2 = ComputeDragAxisParameter(X, Y, ActorWorldPosition, ActorWorldDir);
				if (T2 != -1)
				{
					ActorWorldDir = GOperationHandleBase::GetSelectedObjectDirection(fvector_3d(), fvector_3d(), fvector_3d());
					
					float CameraAndSelectedDistance =
						(EngineMath::ToVector3d(GetWorld()->GetCamera()->GetPosition()) -
							EngineMath::ToVector3d(SelectedObject->GetPosition())).len();

					//摄像机和物体的相对 拖拽相对偏移保持不变
					float DelteRatio = (T2 - LastT2Value) / CameraAndSelectedDistance;

					//每帧的偏移
					float InValueOffset = DelteRatio - RotatorRatio;
					fvector_3d DeltaVector;
					//模型旋转
					{
						//矫正到正确的符号
						float Symbol = GetSymbolByCubeIndex(InValueOffset);

						DeltaVector = ActorWorldDir * Symbol * fabsf(InValueOffset) * 360.f;
					}

					//材质面片旋转
					{
						float SymbolMaterial = GetSymbolMaterialByCubeIndex(InValueOffset);
					
						SetCDValue(DelteRatio * SymbolMaterial);
					}
					
					frotator LastRotation;
					frotator DeltaRotation(DeltaVector.y, DeltaVector.z, DeltaVector.x);

					fquat ActorRotQuat;
					fquat DeltaRotQuat;
					ActorRotQuat.object_to_inertia(LastRotation);
					DeltaRotQuat.object_to_inertia(DeltaRotation);

					fquat ResultQuat;
					if (false)
					{

					}
					else
					{
						ResultQuat = DeltaRotQuat * ActorRotQuat;
					}

					frotator Rot;
					Rot.inertia_to_object(ResultQuat);

					//当作世界
					fvector_3d RotVector(Rot.roll, Rot.pitch, Rot.yaw);

					//
					if (true)
					{
						//按世界方向
						XMMATRIX WorldInverseMatrix;
						EngineMath::BuildInverseMatrix(
							WorldInverseMatrix,
							SelectedObject->GetPosition(),
							SelectedObject->GetScale(),
							SelectedObject->GetRightVector(),
							SelectedObject->GetUPVector(),
							SelectedObject->GetForwardVector());

						XMFLOAT3 XMSelectRot = EngineMath::ToFloat3(RotVector);
						FXMVECTOR SelectRot = XMLoadFloat3(&XMSelectRot);

						XMVECTOR OutSelectRot = XMVector3TransformNormal(SelectRot, WorldInverseMatrix);

						XMFLOAT3 SelectViewRot;
						XMStoreFloat3(&SelectViewRot, OutSelectRot);

						RotVector = EngineMath::ToVector3d(SelectViewRot);
					}

					SelectedObject->SetRotation(RotVector);

					RotatorRatio = DelteRatio;
				}
			}
		}
	}
}

void GRotatorArrow::OnLeftMouseButtonDown(int X, int Y)
{
	Super::OnLeftMouseButtonDown(X, Y);

	if (IsSelectedOperationHandle())
	{
		if (SelectAxisComponent)
		{
			//对CD 做0值的清除
			ResetCDValue();

			ResetVisible(dynamic_cast<CCustomMeshComponent*>(SelectAxisComponent), true);

			bOperationHandleSelect = true;

			fvector_3d ActorWorldPosition;
			fvector_3d ActorWorldDir;
			float T2 = ComputeDragAxisParameter(X, Y, ActorWorldPosition, ActorWorldDir);
			if (T2 != -1)
			{
				RotatorRatio = 0.f;
				LastT2Value = T2;
			}
		}
	}
}

void GRotatorArrow::OnLeftMouseButtonUp(int X, int Y)
{
	Super::OnLeftMouseButtonUp(X, Y);

	if (IsSelectedOperationHandle())
	{
		bOperationHandleSelect = false;

		if (SelectAxisComponent)
		{
			ResetVisible();
		}
	}
}

void GRotatorArrow::OnKeyboardInput(const FInputKey& InKey)
{
	if (SelectedObject)
	{
		if (InKey.KeyName == "E")
		{
			FOperationHandleSelectManage::Get()->ShowSelectedOperationHandle(this);
		
			ResetVisible();
		}
	}
}
