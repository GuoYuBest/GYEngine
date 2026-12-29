#pragma once

#include "../../../Engine/Core/Level.h"

class FPrefabAssetPreview
{
public:
	bool Load(const std::filesystem::path& Path, std::string& Error);
	void Draw();

private:
	void DrawLayout() const;

	std::vector<FPrefabActorDescription> Actors;
	size_t SelectedIndex = 0;
	bool bTopView = false;
};
