#pragma once

#include <array>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <string_view>

struct FInputKeyFrame
{
	static constexpr std::size_t KeyCount = 256;
	std::array<bool, KeyCount> Down{};
	std::array<bool, KeyCount> Pressed{};
	std::array<bool, KeyCount> Released{};
};

struct FInputActionState
{
	bool bDown = false;
	bool bPressed = false;
	bool bReleased = false;
};

class FInputActionMap
{
public:
	static constexpr const wchar_t* FileName = L"InputActions.txt";
	static constexpr std::size_t MaximumFileBytes = 16 * 1024;

	FInputActionMap();

	// Missing files select defaults; a malformed file preserves the previous map.
	bool Load(const std::filesystem::path& Path, std::string& Error);
	void Reset();
	void Update(const FInputKeyFrame& Keys);
	FInputActionState Get(std::string_view Name) const;
	bool IsBoundTo(unsigned Key) const;

private:
	struct FBinding
	{
		unsigned Key = 0;
		FInputActionState State;
	};

	std::map<std::string, FBinding, std::less<>> Bindings;
};
