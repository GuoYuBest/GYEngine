#pragma once

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

enum class EHudAnchor { TopLeft, TopRight, BottomLeft, BottomRight, Center };
enum class EHudElementType { Text, Progress, Button };

struct FHudElement
{
	std::string Id;
	std::wstring Text;
	EHudElementType Type = EHudElementType::Text;
	EHudAnchor Anchor = EHudAnchor::TopLeft;
	float X = 0.f;
	float Y = 0.f;
	float Width = 0.f;
	float Height = 0.f;
	float Progress = 0.f;
	bool bFocused = false;

	bool operator==(const FHudElement& Other) const
	{
		return Id == Other.Id && Text == Other.Text && Type == Other.Type && Anchor == Other.Anchor &&
			X == Other.X && Y == Other.Y && Width == Other.Width && Height == Other.Height && Progress == Other.Progress &&
			bFocused == Other.bFocused;
	}
};

class FGameplayHud
{
public:
	bool SetText(std::string_view Id, std::wstring_view Text, EHudAnchor Anchor, float X, float Y, float FontPixels)
	{
		if (!ValidLayout(Id, Anchor, X, Y) || Text.size() > 1024 || Text.find(L'\0') != std::wstring_view::npos ||
			!std::isfinite(FontPixels) || FontPixels < 8.f || FontPixels > 128.f)
		{
			return false;
		}
		return Set({std::string(Id), std::wstring(Text), EHudElementType::Text, Anchor, X, Y, 0.f, FontPixels, 0.f});
	}

	bool SetProgress(std::string_view Id, float Value, EHudAnchor Anchor, float X, float Y, float Width, float Height)
	{
		if (!ValidLayout(Id, Anchor, X, Y) || !std::isfinite(Value) || !ValidBarExtent(Width) || !ValidBarExtent(Height))
		{
			return false;
		}
		return Set({std::string(Id), {}, EHudElementType::Progress, Anchor, X, Y, Width, Height,
			std::clamp(Value, 0.f, 1.f)});
	}

	bool SetButton(std::string_view Id, std::wstring_view Text, EHudAnchor Anchor, float X, float Y, float FontPixels)
	{
		if (!ValidLayout(Id, Anchor, X, Y) || Text.empty() || Text.size() > 1024 ||
			Text.find(L'\0') != std::wstring_view::npos || !std::isfinite(FontPixels) || FontPixels < 8.f || FontPixels > 128.f)
		{
			return false;
		}
		return Set({std::string(Id), std::wstring(Text), EHudElementType::Button, Anchor, X, Y, 0.f, FontPixels, 0.f,
			Id == FocusedButton});
	}

	void UpdateMenu(bool bNext, bool bAccept)
	{
		PressedButton.clear();
		const auto First = std::find_if(Elements.begin(), Elements.end(), IsButton);
		if (First == Elements.end())
		{
			FocusedButton.clear();
			return;
		}
		auto Selected = Find(FocusedButton);
		if (Selected == Elements.end() || !IsButton(*Selected))
		{
			Selected = First;
		}
		else if (bNext)
		{
			Selected = std::find_if(std::next(Selected), Elements.end(), IsButton);
			if (Selected == Elements.end()) { Selected = First; }
		}
		FocusedButton = Selected->Id;
		for (auto& Element : Elements)
		{
			Element.bFocused = IsButton(Element) && Element.Id == FocusedButton;
		}
		if (bAccept)
		{
			PressedButton = FocusedButton;
		}
	}

	bool WasButtonPressed(std::string_view Id) const { return !Id.empty() && Id == PressedButton; }

	bool Remove(std::string_view Id)
	{
		const auto Found = Find(Id);
		if (Found == Elements.end())
		{
			return false;
		}
		Elements.erase(Found);
		return true;
	}

	void Clear()
	{
		Elements.clear();
		FocusedButton.clear();
		PressedButton.clear();
	}
	const std::vector<FHudElement>& GetElements() const { return Elements; }

private:
	static constexpr size_t MaximumElements = 64;
	static bool IsButton(const FHudElement& Element) { return Element.Type == EHudElementType::Button; }

	static bool ValidLayout(std::string_view Id, EHudAnchor Anchor, float X, float Y)
	{
		return !Id.empty() && Id.size() <= 128 && Anchor >= EHudAnchor::TopLeft && Anchor <= EHudAnchor::Center &&
			std::isfinite(X) && std::isfinite(Y) && std::abs(X) <= 32768.f && std::abs(Y) <= 32768.f;
	}

	static bool ValidBarExtent(float Extent)
	{
		return std::isfinite(Extent) && Extent >= 1.f && Extent <= 8192.f;
	}

	std::vector<FHudElement>::iterator Find(std::string_view Id)
	{
		return std::find_if(Elements.begin(), Elements.end(), [&](const FHudElement& Element) { return Element.Id == Id; });
	}

	bool Set(FHudElement Element)
	{
		const auto Found = Find(Element.Id);
		if (Found != Elements.end())
		{
			*Found = std::move(Element);
			return true;
		}
		if (Elements.size() == MaximumElements)
		{
			return false;
		}
		Elements.push_back(std::move(Element));
		return true;
	}

	std::vector<FHudElement> Elements;
	std::string FocusedButton;
	std::string PressedButton;
};
