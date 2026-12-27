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
#include "../Engine/Interface/DirectXDeviceInterfece.h"
#include "../Engine/Platform/Windows/WindowsEngine.h"
#include "../Engine/Rendering/Enigne/DirectX/Core/DirectXRenderingEngine.h"
#include "SelectEditor/OperationHandle/MoveArrow.h"
#include "SelectEditor/OperationHandle/RotatorArrow.h"
#include "SelectEditor/OperationHandle/ScalingArrow.h"

#include <cstdio>

extern GMoveArrow* MoveArrow;
extern GScalingArrow* ScalingArrow;
extern GRotatorArrow* RotatorArrow;

namespace
{
	void DrawViewportPerformance(const ImGuiDockNode& SceneNode)
	{
		const auto* Engine = IDirectXDeviceInterfece{}.GetEngine();
		const auto* Renderer = Engine ? Engine->GetRenderingEngine() : nullptr;
		if (!Renderer || !SceneNode.IsEmpty())
		{
			return;
		}

		const auto& Performance = Renderer->GetFramePerformance();
		char Fps[32] = "--";
		char Cpu[32] = "--";
		char Gpu[32] = "--";
		if (Performance.FramesPerSecond > 0.0)
		{
			std::snprintf(Fps, sizeof(Fps), "%.0f", Performance.FramesPerSecond);
		}
		if (Performance.CpuRenderMilliseconds > 0.0)
		{
			std::snprintf(Cpu, sizeof(Cpu), "%.2f ms", Performance.CpuRenderMilliseconds);
		}
		if (Performance.GpuSceneMilliseconds > 0.0)
		{
			std::snprintf(Gpu, sizeof(Gpu), "%.2f ms", Performance.GpuSceneMilliseconds);
		}

		const char* Labels[] = { "FPS", "CPU render", "GPU scene" };
		const char* Values[] = { Fps, Cpu, Gpu };
		const float LineHeight = ImGui::GetTextLineHeight();
		const float Scale = LineHeight / 13.f;
		const float Margin = 14.f * Scale;
		const float Padding = 9.f * Scale;
		const float RowHeight = LineHeight + 3.f * Scale;
		const float Width = 170.f * Scale;
		const float Height = 3.f * RowHeight + 2.f * Padding;
		if (SceneNode.Size.x < Width + 2.f * Margin || SceneNode.Size.y < Height + 2.f * Margin)
		{
			return;
		}

		const ImVec2 TopLeft(SceneNode.Pos.x + SceneNode.Size.x - Margin - Width, SceneNode.Pos.y + Margin);
		const ImVec2 BottomRight(TopLeft.x + Width, TopLeft.y + Height);
		// Draw into the workspace so floating editor windows can cover the HUD and viewport input passes through it.
		ImDrawList* DrawList = ImGui::GetWindowDrawList();
		DrawList->PushClipRect(TopLeft, BottomRight, true);
		DrawList->AddRectFilled(TopLeft, BottomRight, IM_COL32(18, 23, 30, 220), 5.f * Scale);
		for (int Row = 0; Row < IM_ARRAYSIZE(Labels); ++Row)
		{
			const float Y = TopLeft.y + Padding + Row * RowHeight;
			DrawList->AddText(ImVec2(TopLeft.x + Padding, Y), IM_COL32(195, 206, 221, 255), Labels[Row]);
			const float ValueWidth = ImGui::CalcTextSize(Values[Row]).x;
			DrawList->AddText(ImVec2(BottomRight.x - Padding - ValueWidth, Y),
				IM_COL32(245, 248, 252, 255), Values[Row]);
		}
		DrawList->PopClipRect();
	}
}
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
#if EDITOR_ENGINE
		if (const ImGuiDockNode* SceneNode = ImGui::DockBuilderGetCentralNode(WorkspaceDockId))
		{
			DrawViewportPerformance(*SceneNode);
		}
#endif
		if (ImGui::GetFrameCount() == 1)
		{
			Engine_Log("Editor workspace: %.0f x %.0f (%s layout).",
				Viewport->WorkSize.x, Viewport->WorkSize.y, bCreateDefaultLayout ? "default" : "saved");
		}
	}

	ImGui::End();
}
