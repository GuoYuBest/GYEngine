#pragma once
#include "../Engine/EngineMacro.h"
#include "CoreMacro.h"

#if EDITOR_ENGINE
class GActorObject;

class FOperationHandleSelectManage
{
public:
	FOperationHandleSelectManage();

	static FOperationHandleSelectManage* Get();
	static void Destroy();

	bool CanHandleViewportMouseInput();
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

public:
	GActorObject* GetSelectedOperationHandle();
private:
	static FOperationHandleSelectManage* InManage;

	//记录当前的操作手柄 方便下次再显示出来
	GActorObject* SelectedOperationHandle;
};

#endif