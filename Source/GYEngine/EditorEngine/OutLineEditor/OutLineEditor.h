#pragma once
#include "../Core/EditorBase.h"
#include "../../Engine/Interface/DirectXDeviceInterfece.h"

class FOutLineEditor :public FEditorBase, public IDirectXDeviceInterfece
{
public:
	explicit FOutLineEditor(bool& InOpen);

	virtual void InitializeEditor();
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();

private:
	bool& bOpen;
};
