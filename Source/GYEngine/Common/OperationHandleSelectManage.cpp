#include "OperationHandleSelectManage.h"

#if EDITOR_ENGINE

#include "../EditorEngine/SelectEditor/OperationHandle/MoveArrow.h"
#include "../EditorEngine/SelectEditor/OperationHandle/RotatorArrow.h"
#include "../EditorEngine/SelectEditor/OperationHandle/ScalingArrow.h"
#include "../Engine/Rendering/Core/DirectX/RenderingPipeline/RenderLayer/RenderLayerManage.h"

extern class GMoveArrow* MoveArrow;
extern class GScalingArrow* ScalingArrow;
extern class GRotatorArrow* RotatorArrow;
extern class GActorObject* SelectedObject;
extern class CMeshComponent* SelectAxisComponent;

FOperationHandleSelectManage* FOperationHandleSelectManage::InManage = nullptr;

FOperationHandleSelectManage::FOperationHandleSelectManage()
	: SelectedOperationHandle(nullptr)
{

}

FOperationHandleSelectManage* FOperationHandleSelectManage::Get()
{
	if (!InManage)
	{
		InManage = new FOperationHandleSelectManage();
	}

	return InManage;
}

void FOperationHandleSelectManage::Destroy()
{
	if (InManage)
	{
		delete InManage;
		InManage = nullptr;
	}
}

void FOperationHandleSelectManage::SetSelectedOperationHandle(GActorObject* InNewSelectedObject)
{
	SelectedOperationHandle = InNewSelectedObject;
}

void FOperationHandleSelectManage::SetSelectedActor(GActorObject* InNewSelectedObject)
{
	if (InNewSelectedObject && !InNewSelectedObject->IsLevelActor())
	{
		return;
	}

	// guoyu: 场景和大纲共用选中对象，同时更新描边和操纵器。
	if (SelectAxisComponent)
	{
		if (auto* Handle = dynamic_cast<GOperationHandleBase*>(SelectedOperationHandle))
		{
			Handle->ResetColor();
		}
		SelectAxisComponent = nullptr;
	}
	SelectedObject = InNewSelectedObject;

	if (FRenderLayerManage* RenderLayers = GetRenderLayerManage())
	{
		RenderLayers->HighlightDisplayObject(SelectedObject);
	}
	if (SelectedObject)
	{
		ShowSelectedOperationHandle();
	}
	else
	{
		HideSelectedOperationHandle();
	}
}

GActorObject* FOperationHandleSelectManage::GetSelectedActor() const
{
	return SelectedObject;
}

GActorObject* FOperationHandleSelectManage::GetSelectedOperationHandle()
{
	return SelectedOperationHandle;
}

void FOperationHandleSelectManage::HideAllOperationHandles()
{
	MoveArrow->SetVisible(false);
	ScalingArrow->SetVisible(false);
	RotatorArrow->SetVisible(false);
}

void FOperationHandleSelectManage::ShowSelectedOperationHandle(GActorObject* InNewSelectedObject)
{
	if (SelectedObject)
	{
		//隐藏所有手柄
		HideAllOperationHandles();

		//操作手柄附加到对象身上
		if (GOperationHandleBase* InHandleBase = dynamic_cast<GOperationHandleBase*>(InNewSelectedObject))
		{
			InHandleBase->SetPosition(SelectedObject->GetPosition());
			InHandleBase->SetVisible(true);
		}

		//记录操作手柄
		SetSelectedOperationHandle(InNewSelectedObject);
	}
}

void FOperationHandleSelectManage::ShowSelectedOperationHandle()
{
	if (SelectedObject)
	{
		if (!SelectedOperationHandle)
		{
			if (MoveArrow)
			{
				MoveArrow->SetPosition(SelectedObject->GetPosition());
				MoveArrow->SetVisible(true);

				SetSelectedOperationHandle(MoveArrow);
			}
		}
		else
		{
			if (GOperationHandleBase* InHandleBase = dynamic_cast<GOperationHandleBase*>(SelectedOperationHandle))
			{
				InHandleBase->SetPosition(SelectedObject->GetPosition());
				InHandleBase->SetVisible(true);
			}
		}
	}
}

void FOperationHandleSelectManage::HideSelectedOperationHandle()
{
	if (GOperationHandleBase* InHandleBase = dynamic_cast<GOperationHandleBase*>(SelectedOperationHandle))
	{
		InHandleBase->SetVisible(false);
	}
}

#endif
