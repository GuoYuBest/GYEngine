#pragma once
#include "../Engine/EngineMacro.h"
#include "CoreMacro.h"

#if EDITOR_ENGINE
#include "../Engine/Interface/DirectXDeviceInterfece.h"
#include <vector>

class GActorObject;

class FOperationHandleSelectManage : private IDirectXDeviceInterfece
{
public:
	FOperationHandleSelectManage();

	static FOperationHandleSelectManage* Get();
	static void Destroy();

public:
	void HideAllOperationHandles();

public:
	void ShowSelectedOperationHandle(GActorObject* InNewSelectedObject);
	void ShowSelectedOperationHandle();
	void HideSelectedOperationHandle();

public:
	//显示新的手柄
	void SetSelectedOperationHandle(GActorObject* InNewSelectedObject);
	//设置选择对象
	void SetSelectedActor(GActorObject* InNewSelectedObject);
	void ToggleSelectedActor(GActorObject* Actor);
	void SetSelectedActors(std::vector<GActorObject*> Actors);
	bool IsActorSelected(const GActorObject* Actor) const;
	const std::vector<GActorObject*>& GetSelectedActors() const { return SelectedActors; }
	GActorObject* GetSelectedActor() const;
	DirectX::XMFLOAT3 MoveSelectedActors(const DirectX::XMFLOAT3& Position);
	DirectX::XMFLOAT3 SnapPosition(const DirectX::XMFLOAT3& Position) const;
	float GetGridSize() const { return GridSize; }
	void SetGridSize(float Size);

public:
	GActorObject* GetSelectedOperationHandle();
private:
	static FOperationHandleSelectManage* InManage;

	//记录当前的操作手柄 方便下次再显示出来
	GActorObject* SelectedOperationHandle;
	std::vector<GActorObject*> SelectedActors;
	float GridSize = 0.f;
};

#endif
