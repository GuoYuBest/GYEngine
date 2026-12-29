#include "PrefabAssetPreview.h"
#include "../../../Engine/Component/BoxCollisionComponent.h"
#include "../../../imgui/imgui.h"

#include <algorithm>

namespace
{
	using FBoxCorners = std::array<DirectX::XMFLOAT3, 8>;

	const char* GetCollisionLabel(EBoxCollisionMode Mode)
	{
		switch (Mode)
		{
		case EBoxCollisionMode::Block: return "Block";
		case EBoxCollisionMode::Overlap: return "Overlap";
		default: return "Disabled";
		}
	}

	ImVec2 ProjectPoint(const DirectX::XMFLOAT3& Point, bool bTopView)
	{
		if (bTopView)
		{
			return { Point.x, -Point.z };
		}
		return { .7071f * (Point.x - Point.z), .4082f * (Point.x + Point.z) - .8165f * Point.y };
	}

	FBoxCorners MakeCollisionCorners(const FPrefabActorDescription& Actor)
	{
		FBoxCorners Corners;
		const auto& Center = Actor.CollisionCenter;
		const auto& Half = Actor.CollisionHalfExtents;
		for (size_t Index = 0; Index < Corners.size(); ++Index)
		{
			Corners[Index] = {
				Center.x + ((Index & 1) ? Half.x : -Half.x),
				Center.y + ((Index & 2) ? Half.y : -Half.y),
				Center.z + ((Index & 4) ? Half.z : -Half.z)
			};
		}
		return Corners;
	}

	struct FProjectedBounds
	{
		ImVec2 Min;
		ImVec2 Max;

		void Include(ImVec2 Point)
		{
			Min.x = (std::min)(Min.x, Point.x);
			Min.y = (std::min)(Min.y, Point.y);
			Max.x = (std::max)(Max.x, Point.x);
			Max.y = (std::max)(Max.y, Point.y);
		}
	};

	template<class FProject>
	void DrawBox(ImDrawList& Draw, const FBoxCorners& Corners, const FProject& ScreenPoint, ImU32 Color, float Thickness)
	{
		for (size_t Index = 0; Index < Corners.size(); ++Index)
		{
			for (size_t Axis = 1; Axis <= 4; Axis <<= 1)
			{
				if ((Index & Axis) == 0)
				{
					Draw.AddLine(ScreenPoint(Corners[Index]), ScreenPoint(Corners[Index | Axis]), Color, Thickness);
				}
			}
		}
	}

	void ShowVector(const char* Label, const DirectX::XMFLOAT3& Value)
	{
		ImGui::Text("%s  %.4g, %.4g, %.4g", Label, Value.x, Value.y, Value.z);
	}
}

bool FPrefabAssetPreview::Load(const std::filesystem::path& Path, std::string& Error)
{
	if (!CLevel::ReadPrefabDescription(Path, Actors, Error))
	{
		return false;
	}
	SelectedIndex = 0;
	bTopView = false;
	return true;
}

void FPrefabAssetPreview::DrawLayout() const
{
	const auto Project = [this](const DirectX::XMFLOAT3& Point) { return ProjectPoint(Point, bTopView); };
	const auto Origin = Project(Actors.front().Position);
	FProjectedBounds Bounds{ Origin, Origin };
	const auto IncludeBox = [&](const FBoxCorners& Corners)
	{
		for (const auto& Corner : Corners)
		{
			Bounds.Include(Project(Corner));
		}
	};
	for (const auto& Actor : Actors)
	{
		Bounds.Include(Project(Actor.Position));
		if (Actor.bHasBoxGeometry)
		{
			IncludeBox(Actor.BoxGeometryCorners);
		}
		if (Actor.CollisionMode != EBoxCollisionMode::Disabled)
		{
			IncludeBox(MakeCollisionCorners(Actor));
		}
	}

	const auto Available = ImGui::GetContentRegionAvail();
	const ImVec2 Size{ (std::max)(1.f, Available.x), std::clamp(Available.y * .48f, 110.f, 250.f) };
	const auto TopLeft = ImGui::GetCursorScreenPos();
	const ImVec2 BottomRight{ TopLeft.x + Size.x, TopLeft.y + Size.y };
	ImGui::Dummy(Size);
	auto& Draw = *ImGui::GetWindowDrawList();
	Draw.PushClipRect(TopLeft, BottomRight, true);
	Draw.AddRectFilled(TopLeft, BottomRight, ImGui::GetColorU32(ImGuiCol_FrameBg));
	const ImVec2 Center{ (Bounds.Min.x + Bounds.Max.x) * .5f, (Bounds.Min.y + Bounds.Max.y) * .5f };
	const ImVec2 ScreenCenter{ TopLeft.x + Size.x * .5f, TopLeft.y + Size.y * .5f };
	const float Scale = (std::min)(
		(std::max)(1.f, Size.x - 24.f) / (std::max)(.01f, Bounds.Max.x - Bounds.Min.x),
		(std::max)(1.f, Size.y - 24.f) / (std::max)(.01f, Bounds.Max.y - Bounds.Min.y));
	const auto ScreenPoint = [&](const DirectX::XMFLOAT3& Point)
	{
		const auto Projected = Project(Point);
		return ImVec2{ ScreenCenter.x + (Projected.x - Center.x) * Scale, ScreenCenter.y + (Projected.y - Center.y) * Scale };
	};
	for (size_t Index = 0; Index < Actors.size(); ++Index)
	{
		const auto& Actor = Actors[Index];
		const bool bSelected = Index == SelectedIndex;
		const ImU32 GeometryColor = bSelected ? IM_COL32(143, 226, 255, 255) : IM_COL32(107, 166, 221, 200);
		const float Thickness = bSelected ? 2.f : 1.f;
		if (Actor.bHasBoxGeometry)
		{
			DrawBox(Draw, Actor.BoxGeometryCorners, ScreenPoint, GeometryColor, Thickness);
		}
		else
		{
			Draw.AddCircleFilled(ScreenPoint(Actor.Position), bSelected ? 3.5f : 2.5f, GeometryColor);
		}
		if (Actor.CollisionMode != EBoxCollisionMode::Disabled)
		{
			DrawBox(Draw, MakeCollisionCorners(Actor), ScreenPoint, IM_COL32(255, 196, 105, 185), Thickness);
		}
	}
	Draw.PopClipRect();
}

void FPrefabAssetPreview::Draw()
{
	ImGui::Text("Actors  %zu", Actors.size());
	if (Actors.empty())
	{
		return;
	}
	ImGui::SameLine();
	ImGui::Checkbox("Top view", &bTopView);
	ImGui::TextDisabled("Schematic: box meshes, actor origins and collision bounds");
	DrawLayout();

	constexpr ImGuiTableFlags Flags = ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY;
	const float Rows = static_cast<float>((std::min)(Actors.size(), size_t{5}));
	if (ImGui::BeginTable("Prefab Actors", 3, Flags, ImVec2(0.f, ImGui::GetTextLineHeightWithSpacing() * (Rows + 1.f))))
	{
		ImGui::TableSetupColumn("Actor");
		ImGui::TableSetupColumn("Type");
		ImGui::TableSetupColumn("Collision");
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableHeadersRow();
		for (size_t Index = 0; Index < Actors.size(); ++Index)
		{
			const auto& Actor = Actors[Index];
			ImGui::PushID(static_cast<int>(Index));
			ImGui::TableNextRow();
			if (ImGui::TableSetColumnIndex(0))
			{
				const auto TextPosition = ImGui::GetCursorScreenPos();
				if (ImGui::Selectable("##Actor", Index == SelectedIndex, ImGuiSelectableFlags_SpanAllColumns))
				{
					SelectedIndex = Index;
				}
				ImGui::GetWindowDrawList()->AddText(TextPosition, ImGui::GetColorU32(ImGuiCol_Text), Actor.Name.c_str());
			}
			if (ImGui::TableSetColumnIndex(1))
			{
				ImGui::TextUnformatted(Actor.Type.c_str());
			}
			if (ImGui::TableSetColumnIndex(2))
			{
				ImGui::TextUnformatted(GetCollisionLabel(Actor.CollisionMode));
			}
			ImGui::PopID();
		}
		ImGui::EndTable();
	}

	const auto& Actor = Actors[SelectedIndex];
	ImGui::Separator();
	ImGui::TextWrapped("%s", Actor.Name.c_str());
	ShowVector("Local position", Actor.Position);
	ShowVector("Scale", Actor.Scale);
	ImGui::Text("Visible  %s", Actor.bVisible ? "Yes" : "No");
	if (Actor.CollisionMode != EBoxCollisionMode::Disabled)
	{
		ShowVector("Collision center", Actor.CollisionCenter);
		ShowVector("Collision half extents", Actor.CollisionHalfExtents);
	}
	if (!Actor.MeshAssetPath.empty())
	{
		ImGui::TextWrapped("Mesh  %s", Actor.MeshAssetPath.c_str());
	}
	for (size_t Index = 0; Index < Actor.MaterialAssetPaths.size(); ++Index)
	{
		const auto& Path = Actor.MaterialAssetPaths[Index];
		ImGui::TextWrapped("Material %zu  %s", Index + 1, Path.empty() ? "Inline" : Path.c_str());
	}
}
