#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

std::filesystem::path ResolveGameplayContent(std::string_view RelativePath, std::wstring_view Extension);
bool WriteGameplayData(std::string_view Slot, std::string_view Data, bool bSettings);
std::optional<std::string> ReadGameplayData(std::string_view Slot, bool bSettings);

class FGameAudio
{
public:
	FGameAudio();
	~FGameAudio();

	bool Play(const std::filesystem::path& Path);
	bool SetVolume(float Volume);
	void Update();

private:
	struct FState;
	std::unique_ptr<FState> State;
	float Volume = 1.f;
};
