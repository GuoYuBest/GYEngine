#include "ProjectGameServices.h"
#include "Core/Path/EnginePath.h"

#include <Windows.h>
#include <objbase.h>
#include <xaudio2.h>
#include <wrl/client.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <vector>

#pragma comment(lib, "xaudio2.lib")
#pragma comment(lib, "ole32.lib")

namespace fs = std::filesystem;

namespace
{
	constexpr size_t MaximumSaveBytes = 1024 * 1024;
	constexpr size_t MaximumAudioBytes = 16 * 1024 * 1024;
	constexpr size_t MaximumSounds = 16;

	bool IsChildPath(const fs::path& Root, const fs::path& Candidate)
	{
		const auto Relative = Candidate.lexically_relative(Root);
		return !Relative.empty() && !Relative.has_root_path() && *Relative.begin() != L"..";
	}

	bool IsSlotName(std::string_view Slot)
	{
		return !Slot.empty() && Slot.size() <= 48 && std::all_of(Slot.begin(), Slot.end(), [](char Ch)
		{
			return (Ch >= 'a' && Ch <= 'z') || (Ch >= 'A' && Ch <= 'Z') ||
				(Ch >= '0' && Ch <= '9') || Ch == '_' || Ch == '-';
		});
	}

	fs::path DataDirectory(bool bSettings, bool bCreate)
	{
		std::error_code Error;
		const auto Project = fs::canonical(fs::path(FEnginePathHelper::GetEngineContentPath()).parent_path(), Error);
		if (Error)
		{
			return {};
		}
		const auto Saved = Project / L"Saved";
		const auto Directory = Saved / (bSettings ? L"GameSettings" : L"GameSaves");
		for (const auto& Part : {Saved, Directory})
		{
			if (bCreate)
			{
				fs::create_directory(Part, Error);
			}
			const auto Status = fs::symlink_status(Part, Error);
			if (Error || !fs::is_directory(Status))
			{
				return {};
			}
		}
		const auto Resolved = fs::canonical(Directory, Error);
		return !Error && IsChildPath(Project, Resolved) ? Resolved : fs::path{};
	}

	bool ReadBytes(const fs::path& Path, size_t Limit, std::vector<char>& Bytes)
	{
		std::ifstream Input(Path, std::ios::binary | std::ios::ate);
		const auto Size = Input.tellg();
		if (Size < 0 || Size > static_cast<std::streamoff>(Limit))
		{
			return false;
		}
		Bytes.resize(static_cast<size_t>(Size));
		Input.seekg(0);
		return Input.read(Bytes.data(), static_cast<std::streamsize>(Bytes.size())) && Input.peek() == EOF;
	}

	bool ReadWave(const std::vector<char>& File, WAVEFORMATEX& Format, const char*& Samples, UINT32& Bytes)
	{
		const auto Word = [&](size_t Offset)
		{
			std::uint32_t Value = 0;
			std::memcpy(&Value, File.data() + Offset, sizeof(Value));
			return Value;
		};
		if (File.size() < 12 || std::memcmp(File.data(), "RIFF", 4) || std::memcmp(File.data() + 8, "WAVE", 4))
		{
			return false;
		}
		const size_t End = size_t(Word(4)) + 8;
		if (End < 12 || End > File.size())
		{
			return false;
		}
		bool bFormat = false;
		for (size_t Offset = 12; Offset + 8 <= End;)
		{
			const size_t Data = Offset + 8;
			const auto Size = Word(Offset + 4);
			if (Size > End - Data || Size + size_t(Size & 1) > End - Data)
			{
				return false;
			}
			if (!std::memcmp(File.data() + Offset, "fmt ", 4))
			{
				if (bFormat || Size < 16)
				{
					return false;
				}
				std::memcpy(&Format, File.data() + Data, 16);
				bFormat = true;
			}
			else if (!std::memcmp(File.data() + Offset, "data", 4) && !Samples)
			{
				Samples = File.data() + Data;
				Bytes = Size;
			}
			Offset = Data + Size + (Size & 1);
		}
		return bFormat && Samples && Bytes && Format.wFormatTag == WAVE_FORMAT_PCM &&
			(Format.nChannels == 1 || Format.nChannels == 2) &&
			(Format.wBitsPerSample == 8 || Format.wBitsPerSample == 16 || Format.wBitsPerSample == 24) &&
			Format.nSamplesPerSec >= 8000 && Format.nSamplesPerSec <= 48000 &&
			Format.nBlockAlign == Format.nChannels * (Format.wBitsPerSample / 8) &&
			Format.nAvgBytesPerSec == Format.nSamplesPerSec * Format.nBlockAlign &&
			Bytes % Format.nBlockAlign == 0;
	}

	bool LoadWaveFile(const fs::path& Path, std::vector<char>& File, WAVEFORMATEX& Format,
		const char*& Samples, UINT32& Bytes, std::string* Error = nullptr)
	{
		if (!ReadBytes(Path, MaximumAudioBytes, File))
		{
			if (Error) { *Error = "Could not read the WAV file. Audio files are limited to 16 MiB."; }
			return false;
		}
		if (!ReadWave(File, Format, Samples, Bytes))
		{
			if (Error) { *Error = "Expected a valid 8-, 16-, or 24-bit PCM WAV (mono or stereo, 8-48 kHz)."; }
			return false;
		}
		return true;
	}

#if EDITOR_ENGINE
	float GetNormalizedSample(const unsigned char* Sample, unsigned SampleBytes)
	{
		if (SampleBytes == 1)
		{
			return (static_cast<int>(Sample[0]) - 128) / 128.f;
		}
		int Value = Sample[0] | (Sample[1] << 8);
		if (SampleBytes == 3)
		{
			Value |= Sample[2] << 16;
		}
		const int SignBit = 1 << (SampleBytes * 8 - 1);
		if (Value & SignBit) { Value -= SignBit * 2; }
		return Value / static_cast<float>(SignBit);
	}
#endif
}

#if EDITOR_ENGINE
bool ReadGameWaveInfo(const fs::path& Path, FGameWaveInfo& Info, std::string& Error)
{
	Error.clear();
	std::vector<char> File;
	WAVEFORMATEX Format{};
	const char* Samples = nullptr;
	UINT32 Bytes = 0;
	if (!LoadWaveFile(Path, File, Format, Samples, Bytes, &Error))
	{
		return false;
	}

	FGameWaveInfo Result;
	Result.SampleRate = Format.nSamplesPerSec;
	Result.ChannelCount = Format.nChannels;
	Result.BitsPerSample = Format.wBitsPerSample;
	Result.FrameCount = Bytes / Format.nBlockAlign;
	constexpr size_t MaximumPeaks = 512;
	const size_t FrameCount = Result.FrameCount;
	const size_t PeakCount = (std::min)(FrameCount, MaximumPeaks);
	const unsigned SampleBytes = Result.BitsPerSample / 8;
	const auto* Pcm = reinterpret_cast<const unsigned char*>(Samples);
	Result.Peaks.reserve(PeakCount);
	for (size_t PeakIndex = 0; PeakIndex < PeakCount; ++PeakIndex)
	{
		const size_t FirstFrame = PeakIndex * FrameCount / PeakCount;
		const size_t EndFrame = (PeakIndex + 1) * FrameCount / PeakCount;
		FWaveformPeak Peak{ 1.f, -1.f };
		for (size_t Frame = FirstFrame; Frame < EndFrame; ++Frame)
		{
			for (unsigned Channel = 0; Channel < Result.ChannelCount; ++Channel)
			{
				const float Value = GetNormalizedSample(Pcm + Frame * Format.nBlockAlign + Channel * SampleBytes, SampleBytes);
				Peak.Minimum = (std::min)(Peak.Minimum, Value);
				Peak.Maximum = (std::max)(Peak.Maximum, Value);
			}
		}
		Result.Peaks.push_back(Peak);
	}
	Info = std::move(Result);
	return true;
}
#endif

fs::path ResolveGameplayContent(std::string_view RelativePath, std::wstring_view Extension)
{
	if (RelativePath.empty() || RelativePath.size() > 1024 ||
		std::any_of(RelativePath.begin(), RelativePath.end(), [](unsigned char Ch) { return Ch < 32 || Ch == ':'; }))
	{
		return {};
	}
	const auto Relative = fs::u8path(RelativePath);
	const auto ExtensionText = Relative.extension().wstring();
	if (Relative.has_root_path() || _wcsicmp(ExtensionText.c_str(), std::wstring(Extension).c_str()) != 0 ||
		std::any_of(Relative.begin(), Relative.end(), [](const fs::path& Part) { return Part == L".." || Part == L"."; }))
	{
		return {};
	}
	std::error_code Error;
	const auto Content = fs::canonical(FEnginePathHelper::GetEngineContentPath(), Error);
	if (Error)
	{
		return {};
	}
	const auto Resolved = fs::canonical(Content / Relative, Error);
	return !Error && IsChildPath(Content, Resolved) && fs::is_regular_file(Resolved, Error) && !Error ?
		Resolved : fs::path{};
}

bool WriteGameplayData(std::string_view Slot, std::string_view Data, bool bSettings)
{
	if (!IsSlotName(Slot) || Data.size() > MaximumSaveBytes)
	{
		return false;
	}
	const auto Folder = DataDirectory(bSettings, true);
	if (Folder.empty())
	{
		return false;
	}
	const auto Target = Folder / (std::string(Slot) + ".dat");
	static std::atomic<unsigned> NextFile{0};
	const auto Temp = Folder / (L".save-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
		std::to_wstring(GetTickCount64()) + L"-" + std::to_wstring(NextFile++) + L".tmp");
	const HANDLE File = CreateFileW(Temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (File == INVALID_HANDLE_VALUE)
	{
		return false;
	}
	DWORD Written = 0;
	const bool bSaved = WriteFile(File, Data.data(), static_cast<DWORD>(Data.size()), &Written, nullptr) &&
		Written == Data.size() && FlushFileBuffers(File);
	CloseHandle(File);
	if (bSaved && MoveFileExW(Temp.c_str(), Target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
	{
		return true;
	}
	DeleteFileW(Temp.c_str());
	return false;
}

std::optional<std::string> ReadGameplayData(std::string_view Slot, bool bSettings)
{
	if (!IsSlotName(Slot))
	{
		return std::nullopt;
	}
	const auto Folder = DataDirectory(bSettings, false);
	if (Folder.empty())
	{
		return std::nullopt;
	}
	std::error_code Error;
	const auto Path = Folder / (std::string(Slot) + ".dat");
	std::vector<char> Bytes;
	if (!fs::is_regular_file(fs::symlink_status(Path, Error)) || Error || !ReadBytes(Path, MaximumSaveBytes, Bytes))
	{
		return std::nullopt;
	}
	return std::string(Bytes.begin(), Bytes.end());
}

struct FGameAudio::FState
{
	struct FSound
	{
		std::vector<char> File;
		IXAudio2SourceVoice* Voice = nullptr;
		~FSound() { if (Voice) { Voice->DestroyVoice(); } }
	};

	Microsoft::WRL::ComPtr<IXAudio2> Engine;
	IXAudio2MasteringVoice* Master = nullptr;
	std::vector<std::unique_ptr<FSound>> Sounds;
	const HRESULT ComResult = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

	~FState()
	{
		Sounds.clear();
		if (Master) { Master->DestroyVoice(); }
		Engine.Reset();
		if (SUCCEEDED(ComResult)) { CoUninitialize(); }
	}
};

FGameAudio::FGameAudio() = default;
FGameAudio::~FGameAudio() = default;

bool FGameAudio::Play(const fs::path& Path)
{
	Update();
	if (Path.empty() || (State && State->Sounds.size() >= MaximumSounds))
	{
		return false;
	}
	auto Sound = std::make_unique<FState::FSound>();
	WAVEFORMATEX Format{};
	const char* Samples = nullptr;
	UINT32 Bytes = 0;
	if (!LoadWaveFile(Path, Sound->File, Format, Samples, Bytes))
	{
		return false;
	}
	if (!State)
	{
		auto Candidate = std::make_unique<FState>();
		if ((FAILED(Candidate->ComResult) && Candidate->ComResult != RPC_E_CHANGED_MODE) ||
			FAILED(XAudio2Create(Candidate->Engine.GetAddressOf())) ||
			FAILED(Candidate->Engine->CreateMasteringVoice(&Candidate->Master)) ||
			FAILED(Candidate->Master->SetVolume(Volume)))
		{
			return false;
		}
		State = std::move(Candidate);
	}
	XAUDIO2_BUFFER Buffer{};
	Buffer.AudioBytes = Bytes;
	Buffer.pAudioData = reinterpret_cast<const BYTE*>(Samples);
	Buffer.Flags = XAUDIO2_END_OF_STREAM;
	if (FAILED(State->Engine->CreateSourceVoice(&Sound->Voice, &Format)) ||
		FAILED(Sound->Voice->SubmitSourceBuffer(&Buffer)) || FAILED(Sound->Voice->Start()))
	{
		return false;
	}
	State->Sounds.push_back(std::move(Sound));
	return true;
}

bool FGameAudio::SetVolume(float InVolume)
{
	if (!std::isfinite(InVolume) || InVolume < 0.f || InVolume > 1.f ||
		(State && FAILED(State->Master->SetVolume(InVolume))))
	{
		return false;
	}
	Volume = InVolume;
	return true;
}

void FGameAudio::Update()
{
	if (State)
	{
		auto& Sounds = State->Sounds;
		Sounds.erase(std::remove_if(Sounds.begin(), Sounds.end(), [](const auto& Sound)
		{
			XAUDIO2_VOICE_STATE Voice{};
			Sound->Voice->GetState(&Voice, XAUDIO2_VOICE_NOSAMPLESPLAYED);
			return Voice.BuffersQueued == 0;
		}), Sounds.end());
	}
}

#if EDITOR_ENGINE
void FGameAudio::Stop()
{
	State.reset();
}

bool FGameAudio::IsPlaying() const
{
	return State && !State->Sounds.empty();
}
#endif
