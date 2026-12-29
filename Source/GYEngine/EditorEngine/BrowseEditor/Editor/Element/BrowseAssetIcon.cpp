#include "BrowseAssetIcon.h"
#include "../Menu/ObjectAssetMenuEditor.h"
#include "../../Core/AssetFileDirectory.h"
#include "../../Preview/AssetPreviewEditor.h"
#include "../../../Core/EditorCommon.h"
#include "../../../MaterialEditor/MaterialEditor.h"
#include "../../../ToolbarEditor/ToolbarEditor.h"
#include "../../../../Engine/Math/EngineMath.h"
#include "Core/AssetAssistLibrary.h"

#include <utility>

namespace
{
	const char* GetAssetTypeLabel(const FBrowserAssetEntry& Asset)
	{
		switch (Asset.Kind)
		{
		case EBrowserAssetKind::Level: return "Level";
		case EBrowserAssetKind::Wave: return "Audio";
		case EBrowserAssetKind::Prefab: return "Prefab";
		default: break;
		}
		switch (Asset.Type)
		{
		case ImportedAsset::EType::Dds: return "Texture";
		case ImportedAsset::EType::Obj: return "OBJ Mesh";
		case ImportedAsset::EType::Fbx: return "FBX Mesh";
		case ImportedAsset::EType::Material: return "Material";
		case ImportedAsset::EType::Invalid: return "Invalid";
		default: return "Blueprint";
		}
	}
}

FBrowseAssetIcon::FBrowseAssetIcon()
{
	IconSize = fvector_2d(64.f);
}

void FBrowseAssetIcon::Draw(const char* AssetName, const FBrowserAssetEntry& Asset, FObjectAssetMenuEditor& AssetMenu)
{
	const auto AssetType = Asset.Type;
	const char* AssetFileName = Asset.Path.c_str();
	const char* TypeLabel = GetAssetTypeLabel(Asset);
	ImGui::BeginGroup();
	{
		//获取开始的位置
		ImVec2 CursorPos = ImGui::GetCursorScreenPos();
		IconPosition.x = CursorPos.x;
		IconPosition.y = CursorPos.y;

		ImGuiIO& IO = ImGui::GetIO();
		ImTextureID AssetTexture = IO.Fonts->TexID;

		float TexWidth = IO.Fonts->TexWidth;
		float TexHeight = IO.Fonts->TexHeight;

		ImVec2 ImIconSize = ImVec2(IconSize.x, IconSize.y);
		ImVec2 UV0 = ImVec2(0.f, 0.f);
		ImVec2 UV1 = ImVec2(32.f / TexWidth, 32.f / TexHeight);
		int SelectFramePadding = 3.f;

		ImGui::PushID(AssetFileName);

		const bool bBlueprint = Asset.Kind == EBrowserAssetKind::Package && AssetType == ImportedAsset::EType::NotImported;
		if (ImGui::ImageButton(
			AssetTexture,
			ImIconSize,
			UV0, UV1,
			SelectFramePadding) && bBlueprint)
		{
			if (const CAssetPackage* Package = AssetAssistLibrary::FindBlueprintByPath(AssetFileName))
			{
				BlueprintEditorSelected::Add(EBlueprintSelectedType::BlueprintSelected_Object, Package->GetAssetName());
			}
			else
			{
				Engine_Log_Error("Blueprint asset is not loaded: %s", AssetFileName);
			}
		}

		const bool bIconHovered = ImGui::IsItemHovered();
		if (bIconHovered && !bBlueprint && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
		{
			if (Asset.Kind == EBrowserAssetKind::Level)
			{
				std::string Error;
				if (!LevelEditor::OpenLevel(Asset.GetFilePath(), Error))
				{
					Engine_Log_Error("Could not open Level '%s': %s", AssetName, Error.c_str());
					LevelEditor::ReportSwitchError(std::move(Error));
				}
			}
			else if (AssetType == ImportedAsset::EType::Material)
			{
				MaterialEditor::Open(AssetFileName);
			}
			else
			{
				AssetPreviewEditor::Open(Asset);
			}
		}
		AssetMenu.DrawAssetActions(Asset.GetFilePath(), bBlueprint);
		if (bIconHovered && !bBlueprint)
		{
			if (Asset.Kind == EBrowserAssetKind::Level)
			{
				ImGui::SetTooltip("%s\nLevel\nDouble-click to open.", AssetName);
			}
			else if (AssetType == ImportedAsset::EType::Dds)
			{
				const auto ContentPath = std::filesystem::path(FEnginePathHelper::GetEngineContentPath());
				const auto MaterialKey = std::filesystem::path(AssetFileName).lexically_relative(ContentPath);
				ImGui::SetTooltip("%s\nDouble-click to preview.\nMaterial key after restart: %s",
					AssetName, MaterialKey.generic_u8string().c_str());
			}
			else
			{
				ImGui::SetTooltip("%s\n%s%s", AssetName, TypeLabel,
					AssetType == ImportedAsset::EType::Material ? "\nDouble-click to edit." :
					AssetType == ImportedAsset::EType::Invalid ? "" : "\nDouble-click to preview.");
			}
		}

		ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 8.f * 9.14f);
		{
			ImGui::TextWrapped("%s", AssetName);
			ImGui::TextDisabled("%s", TypeLabel);
		}
		ImGui::PopTextWrapPos();

		ImGui::PopID();
	}
	ImGui::EndGroup();
}

bool FBrowseAssetIcon::IsInTheScope(const fvector_2d& InCurrentPosition) const
{
	return EngineMath::IsInTheScope(GetIconPosition(), GetIconEndPosition(), InCurrentPosition);
}
