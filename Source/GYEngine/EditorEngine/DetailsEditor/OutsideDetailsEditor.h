#pragma once
#include "DetailsEditor.h"
#include <filesystem>
#include <string>
#include <vector>

class GMesh;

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
	void DrawMeshMaterials(GMesh& Mesh);
	std::vector<std::filesystem::path> StaticMeshAssets;
	std::vector<std::filesystem::path> MaterialAssets;
	std::string MaterialActorId;
	std::string MaterialError;
	bool& bOpen;
};
