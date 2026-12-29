#include "OperationHandleSelectManage.h"

#if EDITOR_ENGINE

#include "../EditorEngine/SelectEditor/OperationHandle/MoveArrow.h"
#include "../EditorEngine/SelectEditor/OperationHandle/RotatorArrow.h"
#include "../EditorEngine/SelectEditor/OperationHandle/ScalingArrow.h"
#include "../Engine/Rendering/Core/DirectX/RenderingPipeline/RenderLayer/RenderLayerManage.h"
#include <algorithm>
#include <cmath>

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
	SetSelectedActors(InNewSelectedObject ? std::vector<GActorObject*>{ InNewSelectedObject } :
		std::vector<GActorObject*>{});
}

void FOperationHandleSelectManage::SetSelectedActors(std::vector<GActorObject*> Actors)
{
	SelectedActors = std::move(Actors);
	// guoyu: 场景和大纲共用选中对象，同时更新描边和操纵器。
	if (SelectAxisComponent)
	{
		if (auto* Handle = dynamic_cast<GOperationHandleBase*>(SelectedOperationHandle))
		{
			Handle->ResetColor();
		}
		SelectAxisComponent = nullptr;
	}
	SelectedObject = SelectedActors.empty() ? nullptr : SelectedActors.back();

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

void FOperationHandleSelectManage::ToggleSelectedActor(GActorObject* Actor)
{
	if (!Actor || !Actor->IsLevelActor())
	{
		return;
	}
	auto Actors = SelectedActors;
	const auto Found = std::find(Actors.begin(), Actors.end(), Actor);
	if (Found == Actors.end())
	{
		Actors.push_back(Actor);
	}
	else
	{
		Actors.erase(Found);
	}
	SetSelectedActors(std::move(Actors));
}

bool FOperationHandleSelectManage::IsActorSelected(const GActorObject* Actor) const
{
	return std::find(SelectedActors.begin(), SelectedActors.end(), Actor) != SelectedActors.end();
}

void FOperationHandleSelectManage::SetGridSize(float Size)
{
	if (std::isfinite(Size) && Size >= 0.f && Size <= 10000.f)
	{
		GridSize = Size;
	}
}

DirectX::XMFLOAT3 FOperationHandleSelectManage::SnapPosition(const DirectX::XMFLOAT3& Position) const
{
	if (GridSize == 0.f)
	{
		return Position;
	}
	const auto Snap = [&](float Value) { return std::round(Value / GridSize) * GridSize; };
	return { Snap(Position.x), Snap(Position.y), Snap(Position.z) };
}

DirectX::XMFLOAT3 FOperationHandleSelectManage::MoveSelectedActors(const DirectX::XMFLOAT3& Position)
{
	if (!SelectedObject)
	{
		return Position;
	}
	auto Snapped = SnapPosition(Position);
	const auto Previous = SelectedObject->GetPosition();
	if (Position.x == Previous.x) { Snapped.x = Previous.x; }
	if (Position.y == Previous.y) { Snapped.y = Previous.y; }
	if (Position.z == Previous.z) { Snapped.z = Previous.z; }
	const DirectX::XMFLOAT3 Delta{ Snapped.x - Previous.x, Snapped.y - Previous.y, Snapped.z - Previous.z };
	for (auto* Actor : SelectedActors)
	{
		const auto Current = Actor->GetPosition();
		Actor->SetPosition({ Current.x + Delta.x, Current.y + Delta.y, Current.z + Delta.z });
	}
	return Snapped;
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
