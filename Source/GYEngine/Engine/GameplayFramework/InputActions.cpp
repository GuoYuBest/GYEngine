#include "InputActions.h"

#include <Windows.h>
#include <algorithm>
#include <fstream>
#include <optional>
#include <set>
#include <sstream>
#include <utility>

namespace
{
	constexpr std::size_t MaximumActionCount = 64;
	constexpr std::size_t MaximumActionNameLength = 32;

	bool IsAsciiLetter(char Ch)
	{
		return (Ch >= 'A' && Ch <= 'Z') || (Ch >= 'a' && Ch <= 'z');
	}

	bool IsAsciiDigit(char Ch)
	{
		return Ch >= '0' && Ch <= '9';
	}

	bool IsActionName(std::string_view Name)
	{
		return !Name.empty() && Name.size() <= MaximumActionNameLength && IsAsciiLetter(Name.front()) &&
			std::all_of(Name.begin(), Name.end(), [](char Ch) { return IsAsciiLetter(Ch) || IsAsciiDigit(Ch) || Ch == '_'; });
	}

	std::string_view Trim(std::string_view Text)
	{
		constexpr std::string_view Whitespace = " \t\r\n";
		const auto First = Text.find_first_not_of(Whitespace);
		return First == Text.npos ? std::string_view{} : Text.substr(First, Text.find_last_not_of(Whitespace) - First + 1);
	}

	std::optional<unsigned> ResolveKey(std::string_view Text)
	{
		std::string Name(Text);
		for (char& Ch : Name)
		{
			if (Ch >= 'a' && Ch <= 'z')
			{
				Ch = static_cast<char>(Ch - 'a' + 'A');
			}
		}
		if (Name.size() == 1 && (IsAsciiLetter(Name[0]) || IsAsciiDigit(Name[0])))
		{
			return static_cast<unsigned>(Name[0]);
		}
		constexpr std::pair<std::string_view, unsigned> Keys[] = {
			{ "NONE", 0 }, { "SPACE", VK_SPACE }, { "ENTER", VK_RETURN }, { "TAB", VK_TAB },
			{ "ESCAPE", VK_ESCAPE }, { "BACKSPACE", VK_BACK }, { "DELETE", VK_DELETE },
			{ "HOME", VK_HOME }, { "END", VK_END }, { "PAGEUP", VK_PRIOR }, { "PAGEDOWN", VK_NEXT },
			{ "UP", VK_UP }, { "DOWN", VK_DOWN }, { "LEFT", VK_LEFT }, { "RIGHT", VK_RIGHT },
			{ "SHIFT", VK_SHIFT }, { "CTRL", VK_CONTROL },
			{ "F1", VK_F1 }, { "F2", VK_F2 }, { "F3", VK_F3 }, { "F4", VK_F4 },
			{ "F5", VK_F5 }, { "F6", VK_F6 }, { "F7", VK_F7 }, { "F8", VK_F8 },
			{ "F9", VK_F9 }, { "F10", VK_F10 }, { "F11", VK_F11 }, { "F12", VK_F12 }
		};
		for (const auto& Key : Keys)
		{
			if (Name == Key.first)
			{
				return Key.second;
			}
		}
		return std::nullopt;
	}
}

FInputActionMap::FInputActionMap()
	: Bindings{ { "MoveForward", { 'W' } }, { "MoveBackward", { 'S' } }, { "MoveLeft", { 'A' } },
		{ "MoveRight", { 'D' } }, { "Jump", { VK_SPACE } }, { "Interact", { 'E' } }, { "Restart", { 'R' } },
		{ "Pause", { VK_ESCAPE } }, { "MenuNext", { VK_TAB } }, { "MenuAccept", { VK_RETURN } } }
{
}

bool FInputActionMap::Load(const std::filesystem::path& Path, std::string& Error)
{
	FInputActionMap Candidate;
	std::error_code FileError;
	const auto Status = std::filesystem::symlink_status(Path, FileError);
	if (Status.type() == std::filesystem::file_type::not_found &&
		(!FileError || FileError == std::errc::no_such_file_or_directory))
	{
		Bindings.swap(Candidate.Bindings);
		return true;
	}
	if (FileError || !std::filesystem::is_regular_file(Status))
	{
		Error = "InputActions.txt must be a regular file.";
		return false;
	}

	std::ifstream Input(Path, std::ios::binary | std::ios::ate);
	const auto Size = Input.tellg();
	if (Size < 0 || Size > static_cast<std::streamoff>(MaximumFileBytes))
	{
		Error = "Could not read InputActions.txt or its size exceeds 16 KiB.";
		return false;
	}
	std::string Contents(static_cast<std::size_t>(Size), '\0');
	Input.seekg(0);
	if (!Input.read(Contents.data(), static_cast<std::streamsize>(Size)) || Input.peek() != EOF ||
		Contents.find('\0') != Contents.npos)
	{
		Error = "Could not read a complete text InputActions.txt.";
		return false;
	}
	if (Contents.compare(0, 3, "\xef\xbb\xbf") == 0)
	{
		Contents.erase(0, 3);
	}
	std::istringstream Lines(std::move(Contents));
	std::set<std::string> Explicit;
	std::string Line;
	for (std::size_t LineNumber = 1; std::getline(Lines, Line); ++LineNumber)
	{
		const auto Text = Trim(std::string_view(Line).substr(0, Line.find('#')));
		if (Text.empty())
		{
			continue;
		}
		const auto Split = Text.find('=');
		const auto Name = Trim(Text.substr(0, Split));
		const auto Key = Split == Text.npos ? std::nullopt : ResolveKey(Trim(Text.substr(Split + 1)));
		if (!IsActionName(Name) || !Key || !Explicit.emplace(Name).second)
		{
			Error = "Invalid or duplicate action binding in InputActions.txt at line " + std::to_string(LineNumber) + ".";
			return false;
		}
		Candidate.Bindings[std::string(Name)] = { *Key };
		if (Candidate.Bindings.size() > MaximumActionCount)
		{
			Error = "InputActions.txt supports at most 64 actions, including defaults.";
			return false;
		}
	}
	Bindings.swap(Candidate.Bindings);
	return true;
}

void FInputActionMap::Reset()
{
	for (auto& Entry : Bindings)
	{
		Entry.second.State = {};
	}
}

void FInputActionMap::Update(const FInputKeyFrame& Keys)
{
	for (auto& Entry : Bindings)
	{
		auto& Binding = Entry.second;
		const auto Key = Binding.Key;
		if (Key == 0)
		{
			continue;
		}
		// Losing focus suppresses pending key edges, but held gameplay actions still release.
		Binding.State = { Keys.Down[Key], Keys.Pressed[Key],
			Keys.Released[Key] || (Binding.State.bDown && !Keys.Down[Key]) };
	}
}

FInputActionState FInputActionMap::Get(std::string_view Name) const
{
	const auto Match = Bindings.find(Name);
	return Match == Bindings.end() ? FInputActionState{} : Match->second.State;
}

bool FInputActionMap::IsBoundTo(unsigned Key) const
{
	return Key != 0 && std::any_of(Bindings.begin(), Bindings.end(),
		[Key](const auto& Entry) { return Entry.second.Key == Key; });
}
