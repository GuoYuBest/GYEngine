#pragma once

#include "../../../Engine/GameplayFramework/ProjectGameServices.h"

class FWaveAssetPreview
{
public:
	bool Load(const std::filesystem::path& Path, std::string& Error);
	void Draw();
	void Stop();
	const FGameWaveInfo& GetInfo() const { return Info; }

private:
	std::filesystem::path SourcePath;
	FGameWaveInfo Info;
	FGameAudio Audio;
	std::string PlaybackError;
};
