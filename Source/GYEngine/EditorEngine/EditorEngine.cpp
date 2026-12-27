#include "EditorEngine.h"
#include "imgui_internal.h"
#include "LogEditor/LogEditor.h"
#include "ToolbarEditor/ToolbarEditor.h"
#include "OutLineEditor/OutLineEditor.h"
#include "DetailsEditor/DetailsEditor.h"
#include "BrowseEditor/BrowseEditor.h"
#include "BrowseEditor/Preview/AssetPreviewEditor.h"
#include "MaterialEditor/MaterialEditor.h"
#include "Core/EditorCommon.h"
#include "DetailsEditor/OutsideDetailsEditor.h"

#if EDITOR_ENGINE
#include "../Engine/Core/World.h"
#include "SelectEditor/OperationHandle/MoveArrow.h"
#include "SelectEditor/OperationHandle/RotatorArrow.h"
#include "SelectEditor/OperationHandle/ScalingArrow.h"

extern GMoveArrow* MoveArrow;
extern GScalingArrow* ScalingArrow;
extern GRotatorArrow* RotatorArrow;
#endif

CEditorEngine::CEditorEngine()
{
	Editors.push_back(std::make_shared<FToolbarEditor>(WindowVisibility));
	Editors.push_back(std::make_shared<FLogEditor>(WindowVisibility.bLog));
	Editors.push_back(std::make_shared<FOutLineEditor>(WindowVisibility.bOutLine));
	Editors.push_back(std::make_shared<FOutsideDetailsEditor>(WindowVisibility.bDetails));
	Editors.push_back(std::make_shared<FBrowseEditor>(WindowVisibility.bBrowse));
}

int CEditorEngine::PreInitialize(
#if defined(_WIN32)
	FWinMainCommandParameters InParameters
#endif // 1
)
{
	return 0;
}

int CEditorEngine::Initialize(
#if defined(_WIN32)
	FWinMainCommandParameters InParameters
#endif
)
{
	return 0;
}

int CEditorEngine::PostInitialize()
{
	return 0;
}

void CEditorEngine::OnResize(int InWidth, int InHeight)
{
}

int CEditorEngine::PreShutdown()
{
	return 0;
}

int CEditorEngine::Shutdown()
{
	return 0;
}

int CEditorEngine::PostShutdown()
{
	return 0;
}

#if EDITOR_ENGINE
void CEditorEngine::ConfigureTestSceneWorkspace()
{
	bTestSceneWorkspace = true;
	WindowVisibility.bBrowse = false;
	WindowVisibility.bLog = false;
}

void CEditorEngine::InitializeOperationHandles(CWorld& World)
{
	if (GMoveArrow* InMoveArrow = World.CreateActorObject<GMoveArrow>())
	{
		InMoveArrow->Rename("Move Gizmo");
		InMoveArrow->CreateMesh();

		MoveArrow = InMoveArrow;
	}

	if (GScalingArrow* InScalingArrow = World.CreateActorObject<GScalingArrow>())
	{
		InScalingArrow->Rename("Scale Gizmo");
		InScalingArrow->CreateMesh();

		ScalingArrow = InScalingArrow;
	}

	if (GRotatorArrow* InRotatorArrow = World.CreateActorObject<GRotatorArrow>())
	{
		InRotatorArrow->Rename("Rotate Gizmo");
		InRotatorArrow->CreateMesh();

		RotatorArrow = InRotatorArrow;
	}
}
#endif

void CEditorEngine::InitializeEditor()
{
	ImGuiIO& IO = ImGui::GetIO();
	IO.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

	for (auto &Tmp : Editors)
	{
		Tmp->InitializeEditor();
	}
}

void CEditorEngine::DrawEditor(float DeltaTime)
{
	DrawWorkspace();

	for (auto& Tmp : Editors)
	{
		Tmp->DrawEditor(DeltaTime);
	}

	BlueprintEditorSelected::Tick(DeltaTime);
	AssetPreviewEditor::Draw(DeltaTime);
	MaterialEditor::Draw(DeltaTime);
}

void CEditorEngine::ShutdownEditor()
{
	AssetPreviewEditor::Shutdown();
	MaterialEditor::Shutdown();
	for (auto& Tmp : Editors)
	{
		Tmp->ShutdownEditor();
	}
}

void CEditorEngine::DrawWorkspace()
{
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(Viewport->WorkPos);
	ImGui::SetNextWindowSize(Viewport->WorkSize);
	ImGui::SetNextWindowViewport(Viewport->ID);

	const ImGuiWindowFlags WorkspaceFlags = ImGuiWindowFlags_NoDocking |
		ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
		ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
		ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBackground;
	const ImGuiDockNodeFlags DockFlags = ImGuiDockNodeFlags_PassthruCentralNode;

	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	ImGui::Begin("GY Workspace", nullptr, WorkspaceFlags);
	ImGui::PopStyleVar(3);

	if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_DockingEnable)
	{
		// guoyu:保留旧版工作区的 DockSpace ID，用户已保存的停靠布局仍可恢复。
		constexpr ImGuiID WorkspaceDockId = 0x79142A64;
		const bool bCreateDefaultLayout = ImGui::DockBuilderGetNode(WorkspaceDockId) == nullptr &&
			Viewport->WorkSize.x > 0.0f && Viewport->WorkSize.y > 0.0f;
		if (bCreateDefaultLayout)
		{
			ImGui::DockBuilderAddNode(WorkspaceDockId, ImGuiDockNodeFlags_DockSpace | DockFlags);
			ImGui::DockBuilderSetNodeSize(WorkspaceDockId, Viewport->WorkSize);

			ImGuiID ScenePanel = WorkspaceDockId;
			const float OutlineWidth = bTestSceneWorkspace ? 0.13f : 0.17f;
			const float DetailsWidth = bTestSceneWorkspace ? 0.19f : 0.25f;
			const ImGuiID OutlinePanel = ImGui::DockBuilderSplitNode(ScenePanel, ImGuiDir_Left, OutlineWidth, nullptr, &ScenePanel);
			const ImGuiID DetailsPanel = ImGui::DockBuilderSplitNode(ScenePanel, ImGuiDir_Right, DetailsWidth, nullptr, &ScenePanel);
			if (!bTestSceneWorkspace)
			{
				ImGuiID BottomPanel = ImGui::DockBuilderSplitNode(ScenePanel, ImGuiDir_Down, 0.27f, nullptr, &ScenePanel);
				const ImGuiID LogPanel = ImGui::DockBuilderSplitNode(BottomPanel, ImGuiDir_Right, 0.30f, nullptr, &BottomPanel);
				ImGui::DockBuilderDockWindow("Browse Editor", BottomPanel);
				ImGui::DockBuilderDockWindow("Log", LogPanel);
			}

			ImGui::DockBuilderDockWindow("OutLine", OutlinePanel);
			ImGui::DockBuilderDockWindow("DetailsEditor", DetailsPanel);
			ImGui::DockBuilderFinish(WorkspaceDockId);
		}

		ImGui::DockSpace(WorkspaceDockId, ImVec2(0.0f, 0.0f), DockFlags);
		if (ImGui::GetFrameCount() == 1)
		{
			Engine_Log("Editor workspace: %.0f x %.0f (%s layout).",
				Viewport->WorkSize.x, Viewport->WorkSize.y, bCreateDefaultLayout ? "default" : "saved");
		}
	}

	ImGui::End();
}
