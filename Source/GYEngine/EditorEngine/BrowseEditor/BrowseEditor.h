#pragma once
#include "../Core/EditorBase.h"
#include "Editor/Menu/FolderMenuEditor.h"

class FBrowseEditor :public FEditorBase
{
public:
	explicit FBrowseEditor(bool& InOpen);

public:
	virtual void InitializeEditor();
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();

protected:
	class FAssetEditor* AssetEditor;
	class FFileEditor* FileEditor;
	class FAssetMenuEditor* AssetMenuEditor;

private:
	FFolderMenuEditor FolderMenuEditor;
	bool& bOpen;
};
