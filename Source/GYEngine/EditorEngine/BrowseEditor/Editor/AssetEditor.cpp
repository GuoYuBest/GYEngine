#include "AssetEditor.h"
#include "../Core/AssetEditorCommon.h"
#include "../../../Engine/Math/EngineMath.h"

#include <algorithm>
#include <filesystem>

void FAssetEditor::InitializeEditor()
{
	AssetMenu.InitializeEditor();
}

void FAssetEditor::DrawEditor(float DeltaTime)
{
	Icons.clear();

	static ImGuiTextFilter Filter;

	Filter.Draw();

	if (!CurrentSelectAssetPath.expired())
	{
		auto SelectAssetPath = CurrentSelectAssetPath.lock();

		Geometry.CanvasSize = ImGui::GetContentRegionAvail();
		const float IconStride = 76.f;
		const int Columns = (std::max)(1, static_cast<int>(Geometry.CanvasSize.x / IconStride));
		size_t VisibleCount = 0;
		for (const FBrowserAssetEntry& Asset : SelectAssetPath->Assets)
		{
			const auto AssetName = std::filesystem::path(Asset.Path).filename().u8string();
			if (!Filter.PassFilter(AssetName.c_str()))
			{
				continue;
			}

			if (VisibleCount % Columns != 0)
			{
				ImGui::SameLine();
			}

			Icons.emplace_back();
			Icons.back().Draw(AssetName.c_str(), Asset.Path.c_str(), Asset.Type, AssetMenu);
			++VisibleCount;
		}

		ImGuiIO& IO = ImGui::GetIO();
		Geometry.MousePos.x = IO.MousePos.x;
		Geometry.MousePos.y = IO.MousePos.y;

		OnMouseDragging();
	}

	AssetMenu.DrawEditor(DeltaTime);
}

void FAssetEditor::ShutdownEditor()
{
	AssetMenu.ShutdownEditor();
}

bool FAssetEditor::IsInTheScope(const fvector_2d& InCurrentPosition) const
{
	for (auto& Tmp : Icons)
	{
		if (Tmp.IsInTheScope(InCurrentPosition))
		{
			return true;
		}
	}

	return false;
}

void FAssetEditor::OnMouseDragging()
{
	if (ImGui::IsMouseDragging(0))
	{
		if (Geometry.OperationCommand == EAssetOperationCommand::ASSETOPERATION_NONE)
		{
			if (IsInTheScope(Geometry.MousePos))
			{
				Geometry.OperationCommand = EAssetOperationCommand::ASSETOPERATION_DRAG;
			}
		}
		else if(Geometry.OperationCommand == EAssetOperationCommand::ASSETOPERATION_DRAG)
		{
			ImDrawList* DrawList = ImGui::GetWindowDrawList();

			ImGuiIO& IO = ImGui::GetIO();

			//
			Geometry.DeltaValue.x += IO.MouseDelta.x;
			Geometry.DeltaValue.y += IO.MouseDelta.y;

			fvector_2d EndPosition = Geometry.MousePos + fvector_2d(72.f);

			ImVec2 P0 = ImVec2(Geometry.MousePos.x, Geometry.MousePos.y);
			ImVec2 P1 = ImVec2(EndPosition.x, EndPosition.y);

			ImGui::PushClipRect(P0, P1, false);
			DrawList->AddRectFilled(
				P0,
				P1, IM_COL32(36, 70, 110, 255));
			ImGui::PopClipRect();
		}
	}
	else
	{
		if (Geometry.OperationCommand == EAssetOperationCommand::ASSETOPERATION_DRAG)
		{
			Geometry.OperationCommand = EAssetOperationCommand::ASSETOPERATION_NONE;
			Geometry.DeltaValue = fvector_2d();
		}
	}
}
