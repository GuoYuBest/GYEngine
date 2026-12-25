#include "BrowseAssetIcon.h"
#include "../Menu/ObjectAssetMenuEditor.h"
#include "../../../Core/EditorCommon.h"
#include "../../../../Engine/Math/EngineMath.h"
#include "Core/AssetAssistLibrary.h"

FBrowseAssetIcon::FBrowseAssetIcon()
{
	IconSize = fvector_2d(64.f);
}

void FBrowseAssetIcon::Draw(const char* AssetName, const char* AssetFileName, FObjectAssetMenuEditor& AssetMenu)
{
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

		if (ImGui::ImageButton(
			AssetTexture,
			ImIconSize,
			UV0, UV1,
			SelectFramePadding))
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

		AssetMenu.DrawAssetActions(AssetFileName);

		ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 8.f * 9.14f);
		{
			ImGui::TextWrapped("%s", AssetName);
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
