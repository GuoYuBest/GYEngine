#pragma once
#include "../Engine/EngineMacro.h"
#include "CoreMacro.h"

#if EDITOR_ENGINE
#include "../Engine/Interface/DirectXDeviceInterfece.h"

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
	GActorObject* GetSelectedActor() const;

public:
	GActorObject* GetSelectedOperationHandle();
private:
	static FOperationHandleSelectManage* InManage;

	//记录当前的操作手柄 方便下次再显示出来
	GActorObject* SelectedOperationHandle;
};

#endif
