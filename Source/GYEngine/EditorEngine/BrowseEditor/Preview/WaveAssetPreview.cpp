#include "WaveAssetPreview.h"
#include "../../../imgui/imgui.h"

#include <utility>

namespace
{
	void DrawWaveform(const std::vector<FWaveformPeak>& Peaks)
	{
		const ImVec2 Size{ ImGui::GetContentRegionAvail().x, 112.f };
		if (Size.x < 2.f || Peaks.empty())
		{
			return;
		}
		const ImVec2 Min = ImGui::GetCursorScreenPos();
		const ImVec2 Max{ Min.x + Size.x, Min.y + Size.y };
		const float Center = Min.y + Size.y * 0.5f;
		const float Amplitude = Size.y * 0.5f - 4.f;
		const float Step = Size.x / static_cast<float>(Peaks.size());
		const auto LineColor = ImGui::GetColorU32(ImGuiCol_PlotLines);
		auto* DrawList = ImGui::GetWindowDrawList();
		DrawList->AddRectFilled(Min, Max, ImGui::GetColorU32(ImGuiCol_FrameBg));
		DrawList->AddLine({ Min.x, Center }, { Max.x, Center }, ImGui::GetColorU32(ImGuiCol_Border));
		for (size_t Index = 0; Index < Peaks.size(); ++Index)
		{
			const auto& Peak = Peaks[Index];
			const float X = Min.x + (static_cast<float>(Index) + 0.5f) * Step;
			DrawList->AddLine({ X, Center - Peak.Maximum * Amplitude }, { X, Center - Peak.Minimum * Amplitude }, LineColor);
		}
		ImGui::Dummy(Size);
	}
}

bool FWaveAssetPreview::Load(const std::filesystem::path& Path, std::string& Error)
{
	FGameWaveInfo Candidate;
	if (!ReadGameWaveInfo(Path, Candidate, Error))
	{
		return false;
	}

	Stop();
	SourcePath = Path;
	Info = std::move(Candidate);
	PlaybackError.clear();
	return true;
}

void FWaveAssetPreview::Draw()
{
	Audio.Update();
	const bool bPlaying = Audio.IsPlaying();
	ImGui::Text("%.3f s  |  %u Hz  |  %s  |  %u-bit PCM", Info.GetDurationSeconds(), Info.SampleRate,
		Info.ChannelCount == 1 ? "Mono" : "Stereo", Info.BitsPerSample);
	DrawWaveform(Info.Peaks);

	ImGui::BeginDisabled(bPlaying);
	if (ImGui::Button("Play"))
	{
		PlaybackError = Audio.Play(SourcePath) ? "" : "Could not start WAV playback.";
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	ImGui::BeginDisabled(!bPlaying);
	if (ImGui::Button("Stop"))
	{
		Stop();
	}
	ImGui::EndDisabled();

	if (!PlaybackError.empty())
	{
		ImGui::TextWrapped("%s", PlaybackError.c_str());
	}
}

void FWaveAssetPreview::Stop()
{
	Audio.Stop();
}
