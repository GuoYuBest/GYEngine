#pragma once
#include "../../Core/EditorBase.h"
#include "Element/BrowseAssetIcon.h"
#include "Menu/ObjectAssetMenuEditor.h"
#include "../Core/BrowseEditorType.h"

class FAssetEditor :public FEditorBase
{
public:
	virtual void InitializeEditor();
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();

public:
	bool IsInTheScope(const fvector_2d& InCurrentPosition) const;

public:
	void OnMouseDragging();

protected:
	std::vector<FBrowseAssetIcon> Icons;
	FAssetGeometry Geometry{};
	FObjectAssetMenuEditor AssetMenu;
};