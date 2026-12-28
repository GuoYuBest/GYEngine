#pragma once
#include "DetailsEditor.h"
#include <filesystem>
#include <vector>

class FOutsideDetailsEditor :public FDetailsEditor
{
	typedef FDetailsEditor Super;
public:
	explicit FOutsideDetailsEditor(bool& InOpen);
public:
	virtual void InitializeEditor();
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();

private:
	void DrawStaticMeshDetails(GActorObject& Actor);
	std::vector<std::filesystem::path> StaticMeshAssets;
	bool& bOpen;
};
