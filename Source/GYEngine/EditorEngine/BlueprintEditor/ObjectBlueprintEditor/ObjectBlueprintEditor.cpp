#include "ObjectBlueprintEditor.h"

#include <algorithm>
#include "Toolbar/ObjectBlueprintToolbarEditor.h"
#include "Details/ObjectDetailsEditor.h"
#include "Graphic/ObjectGraphicBlueprintEditor.h"
#include "../Core/BlueprintConnection/BlueprintConnectionType.h"
#include "../Core/BlueprintConnection/BlueprintConnectionManage.h"
#include "../Core/BlueprintConnection/BlueprintConnectionExtend/BlueprintBezierCubicConnection.h"
#include "../Core/BlueprintConnection/BlueprintConnectionExtend/BlueprintLineConnection.h"
#include "../Core/BlueprintConnection/BlueprintConnectionExtend/BlueprintBezierQuadraticConnection.h"
#include "ToolButton/ObjectBlueprintToolButtonEditor.h"

FObjectBlueprintEditor::FObjectBlueprintEditor()
	:Super()
{
}

void FObjectBlueprintEditor::InitializeEditor()
{
	Super::InitializeEditor();

	FBlueprintConnectionManage::Get()->RegisterConnection(
		EObjectConnectionType::OBJECT_BLUEPRINT,
		std::make_shared<FBlueprintLineConnection>());



	Editors.insert({ "Detail",make_shared<FObjectDetailsEditor>() });
	Editors.insert({ "Toolbar",make_shared<FObjectBlueprintToolbarEditor>() });
	Editors.insert({ "Graphic",make_shared<FObjectGraphicBlueprintEditor>() });
	Editors.insert({ "ToolButton",make_shared<FObjectBlueprintToolButtonEditor>() });

	if (FGraphicBlueprintEditor* InGraphicBlueprintEditor = dynamic_cast<FGraphicBlueprintEditor*>(Editors["Graphic"].get()))
	{
		InGraphicBlueprintEditor->SetBlueprintAssetName(BlueprintName);
	}

	for (auto& Tmp : Editors)
	{
		Tmp.second->InitializeEditor();
	}

	dynamic_cast<FObjectBlueprintToolButtonEditor*>(Editors["ToolButton"].get())
		->SetGraphicBlueprintEditor(
	dynamic_cast<FObjectGraphicBlueprintEditor*>(Editors["Graphic"].get()));
}

void FObjectBlueprintEditor::DrawEditor(float DeltaTime)
{
	Super::DrawEditor(DeltaTime);

	const ImVec2 WorkSize = ImGui::GetMainViewport()->WorkSize;
	const ImVec2 MaxWindowSize((std::max)(WorkSize.x, 1.0f), (std::max)(WorkSize.y, 1.0f));
	const float DisplayScale = ImGui::GetIO().FontGlobalScale;
	const ImVec2 MinWindowSize((std::min)(420.0f * DisplayScale, MaxWindowSize.x),
		(std::min)(280.0f * DisplayScale, MaxWindowSize.y));
	ImGui::SetNextWindowSize(ImVec2(MaxWindowSize.x * 0.72f, MaxWindowSize.y * 0.78f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSizeConstraints(MinWindowSize, MaxWindowSize);
	
	// guoyu:仅为与内置面板同名的蓝图分配独立窗口 ID，保留其他蓝图的布局标识。
	const bool bMatchesEditorPanel = BlueprintName == "Browse Editor" || BlueprintName == "OutLine" ||
		BlueprintName == "DetailsEditor" || BlueprintName == "Log" || BlueprintName == "Hell" ||
		BlueprintName == "GY Workspace";
	const auto WindowName = bMatchesEditorPanel ? BlueprintName + "###BlueprintAsset/" + BlueprintName : BlueprintName;
	if (ImGui::Begin(WindowName.c_str(), &bOpenBlueprint, ImGuiWindowFlags_MenuBar))
	{
		//Toolbar
		Editors["Toolbar"]->DrawEditor(DeltaTime);

		Editors["ToolButton"]->DrawEditor(DeltaTime);

		const float DetailsWidth = ImGui::GetContentRegionAvail().x * 0.29f;
		ImGui::BeginChild("ObjectDetailsEditor", ImVec2(DetailsWidth, 0), true);
		{
			Editors["Detail"]->DrawEditor(DeltaTime);
		}
		ImGui::EndChild();

		ImGui::SameLine();

		ImGui::BeginChild("EventChildTab", ImVec2(0, -ImGui::GetFrameHeightWithSpacing()), true);
		{
			if (ImGui::BeginTabBar("EventTab", ImGuiTabBarFlags_None))
			{
				if (ImGui::BeginTabItem("BlueprintGraphic"))
				{
					Editors["Graphic"]->DrawEditor(DeltaTime);

					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("BlueprintView"))
				{

					ImGui::EndTabItem();
				}

				ImGui::EndTabBar();
			}
		}
		ImGui::EndChild();
	}
	ImGui::End();
}

void FObjectBlueprintEditor::ShutdownEditor()
{
	for (auto& Tmp : Editors)
	{
		Tmp.second->ShutdownEditor();
	}
}