#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#if EDITOR_ENGINE
#include <vector>
#endif

std::filesystem::path ResolveGameplayContent(std::string_view RelativePath, std::wstring_view Extension);
bool WriteGameplayData(std::string_view Slot, std::string_view Data, bool bSettings);
std::optional<std::string> ReadGameplayData(std::string_view Slot, bool bSettings);

#if EDITOR_ENGINE
struct FWaveformPeak
{
	float Minimum = 0.f;
	float Maximum = 0.f;
};

struct FGameWaveInfo
{
	unsigned SampleRate = 0;
	unsigned ChannelCount = 0;
	unsigned BitsPerSample = 0;
	unsigned FrameCount = 0;
	std::vector<FWaveformPeak> Peaks;

	double GetDurationSeconds() const
	{
		return SampleRate ? FrameCount / static_cast<double>(SampleRate) : 0.;
	}
};

bool ReadGameWaveInfo(const std::filesystem::path& Path, FGameWaveInfo& Info, std::string& Error);
#endif

class FGameAudio
{
public:
	FGameAudio();
	~FGameAudio();

	bool Play(const std::filesystem::path& Path);
	bool SetVolume(float Volume);
	void Update();
#if EDITOR_ENGINE
	void Stop();
	bool IsPlaying() const;
#endif

private:
	struct FState;
	std::unique_ptr<FState> State;
	float Volume = 1.f;
};
