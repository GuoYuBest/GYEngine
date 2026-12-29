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
#include "../Common/OperationHandleSelectManage.h"
#include "../Engine/Actor/Light/Core/Light.h"
#include "../Engine/Actor/Pawn.h"
#include "../Engine/Actor/TriggerVolume.h"
#include "../Engine/Collision/CollisionSceneQuery.h"
#include "../Engine/Component/Light/Core/LightComponent.h"
#include "../Engine/Core/Camera.h"
#include "../Engine/Core/World.h"
#include "../Engine/Interface/DirectXDeviceInterfece.h"
#include "../Engine/Library/RaycastSystemLibrary.h"
#include "../Engine/Platform/Windows/WindowsEngine.h"
#include "../Engine/Rendering/Enigne/DirectX/Core/DirectXRenderingEngine.h"
#include "SelectEditor/OperationHandle/MoveArrow.h"
#include "SelectEditor/OperationHandle/RotatorArrow.h"
#include "SelectEditor/OperationHandle/ScalingArrow.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>

extern GMoveArrow* MoveArrow;
extern GScalingArrow* ScalingArrow;
extern GRotatorArrow* RotatorArrow;
extern bool bOperationHandleSelect;

namespace
{
	constexpr char ActorPlacementPayload[] = "GY_PLACE_ACTOR";

	void DrawActorPlacementEntry(const char* Label, EPlaceableActorType Type)
	{
		ImGui::Selectable(Label);
		if (ImGui::BeginDragDropSource())
		{
			ImGui::SetDragDropPayload(ActorPlacementPayload, &Type, sizeof(Type));
			ImGui::TextUnformatted(Label);
			ImGui::EndDragDropSource();
		}
	}

	void DrawPlaceActorsPanel(bool& bOpen)
	{
		if (!bOpen)
		{
			return;
		}

		constexpr struct
		{
			const char* Label;
			EPlaceableActorType Type;
		} Entries[] = {
			{ "Actor", EPlaceableActorType::Actor },
			{ "Static Mesh", EPlaceableActorType::StaticMesh },
			{ "Pawn", EPlaceableActorType::Pawn },
			{ "Camera", EPlaceableActorType::Camera },
			{ "Trigger Volume", EPlaceableActorType::TriggerVolume }
		}, Lights[] = {
			{ "Directional Light", EPlaceableActorType::DirectionalLight },
			{ "Point Light", EPlaceableActorType::PointLight },
			{ "Spot Light", EPlaceableActorType::SpotLight },
			{ "Rect Light", EPlaceableActorType::RectLight }
		};
		const auto* Viewport = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(ImVec2(Viewport->WorkPos.x + 8.f, Viewport->WorkPos.y + Viewport->WorkSize.y - 328.f),
			ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(180.f, 320.f), ImGuiCond_FirstUseEver);
		if (ImGui::Begin("Place Actors", &bOpen))
		{
			ImGui::TextDisabled("Drag into the scene");
			for (const auto& Entry : Entries)
			{
				DrawActorPlacementEntry(Entry.Label, Entry.Type);
			}
			ImGui::Separator();
			ImGui::TextDisabled("Primitives");
			for (const auto Type : CLevel::StaticMeshPrimitives)
			{
				DrawActorPlacementEntry(CLevel::GetStaticMeshPrimitiveLabel(Type), Type);
			}
			ImGui::Separator();
			ImGui::TextDisabled("Lights");
			for (const auto& Entry : Lights)
			{
				DrawActorPlacementEntry(Entry.Label, Entry.Type);
			}
			ImGui::Separator();
			ImGui::TextDisabled("Environment");
			DrawActorPlacementEntry("Sky Sphere", EPlaceableActorType::SkySphere);
		}
		ImGui::End();
	}

	void HandleActorPlacementDrop(const ImGuiDockNode& SceneNode, CWindowsEngine& Engine)
	{
		const auto* Payload = ImGui::GetDragDropPayload();
		const ImRect Bounds(SceneNode.Pos, ImVec2(SceneNode.Pos.x + SceneNode.Size.x, SceneNode.Pos.y + SceneNode.Size.y));
		// The central dock node passes input through to the scene, so it has no ImGui item to accept a payload.
		if (!Payload || !Payload->IsDataType(ActorPlacementPayload) || !SceneNode.IsEmpty() ||
			ImGui::GetCurrentContext()->HoveredWindowUnderMovingWindow || !Bounds.Contains(ImGui::GetMousePos()))
		{
			return;
		}

		ImGui::GetWindowDrawList()->AddRect(Bounds.Min, Bounds.Max, ImGui::GetColorU32(ImGuiCol_DragDropTarget), 0.f, 0, 2.f);
		if (!ImGui::IsMouseReleased(ImGuiMouseButton_Left) || Payload->DataSize != static_cast<int>(sizeof(EPlaceableActorType)))
		{
			return;
		}

		auto* World = Engine.GetWorld();
		const ImVec2 Mouse = ImGui::GetMousePos();
		const ImVec2 Origin = ImGui::GetMainViewport()->Pos;
		const auto ScreenX = static_cast<int>(Mouse.x - Origin.x);
		const auto ScreenY = static_cast<int>(Mouse.y - Origin.y);
		XMVECTOR RayOrigin;
		XMVECTOR RayDirection;
		XMMATRIX InverseView;
		if (!World || !FRaycastSystemLibrary::GetRaycastByScreenParam(World, fvector_2id(ScreenX, ScreenY),
			RayOrigin, RayDirection, InverseView))
		{
			return;
		}

		FCollisionResult Hit;
		const bool bHitSurface = FCollisionSceneQuery::RaycastSingle(World, RayOrigin, RayDirection, InverseView, Hit, true);
		RayOrigin = XMVector3TransformCoord(RayOrigin, InverseView);
		RayDirection = XMVector3Normalize(XMVector3TransformNormal(RayDirection, InverseView));
		constexpr float DefaultPlacementDistance = 12.f;
		float Distance = DefaultPlacementDistance;
		if (bHitSurface)
		{
			Distance = Hit.Distance;
		}
		else if (std::abs(XMVectorGetY(RayDirection)) > 0.001f)
		{
			const float GroundDistance = -XMVectorGetY(RayOrigin) / XMVectorGetY(RayDirection);
			if (GroundDistance > 0.f && GroundDistance < 100.f)
			{
				Distance = GroundDistance;
			}
		}

		XMFLOAT3 Position;
		XMStoreFloat3(&Position, RayOrigin + RayDirection * Distance);
		EPlaceableActorType Type;
		std::memcpy(&Type, Payload->Data, sizeof(Type));
		if (!Engine.QueueActorPlacement(Type, Position))
		{
			Engine_Log_Error("Could not queue placement in the current level.");
		}
	}

	void DrawPausedPanel(const char* Name, bool bOpen)
	{
		if (bOpen)
		{
			// Keep the existing dock node and its input boundary during Play.
			ImGui::Begin(Name);
			ImGui::End();
		}
	}

	void DrawViewportCollisionBoxes(const CWorld& World, const ImVec2& ClipMin, const ImVec2& ClipMax)
	{
		const auto* Camera = World.GetCamera();
		if (!Camera || Camera->GetWidth() <= 0 || Camera->GetHeight() <= 0)
		{
			return;
		}
		const auto ViewProjection = XMLoadFloat4x4(&Camera->ViewMatrix) * XMLoadFloat4x4(&Camera->ProjectMatrix);
		const auto Origin = ImGui::GetMainViewport()->Pos;
		const auto* Selected = FOperationHandleSelectManage::Get()->GetSelectedActor();
		auto* Draw = ImGui::GetWindowDrawList();
		Draw->PushClipRect(ClipMin, ClipMax, true);
		for (const auto* Actor : World.GetActors())
		{
			if (!Actor || !Actor->IsLevelActor() || Actor->IsPeriodOfDestruction())
			{
				continue;
			}
			const bool bTrigger = dynamic_cast<const GTriggerVolume*>(Actor) != nullptr;
			const auto* Pawn = dynamic_cast<const GPawn*>(Actor);
			const auto& Collision = Actor->GetBoxCollision();
			if (!bTrigger && (Actor != Selected ||
				(Collision.Mode == EBoxCollisionMode::Disabled && !(Pawn && Pawn->GetRunnerMovement().bEnabled))))
			{
				continue;
			}
			const auto Bounds = Collision.GetBounds(*Actor);
			if (!CBoxCollisionComponent::HasVolume(Bounds))
			{
				continue;
			}
			XMFLOAT4 Corners[8];
			for (unsigned Index = 0; Index < 8; ++Index)
			{
				const XMFLOAT3 Point{
					Bounds.Center.x + (Index & 1 ? Bounds.Extents.x : -Bounds.Extents.x),
					Bounds.Center.y + (Index & 2 ? Bounds.Extents.y : -Bounds.Extents.y),
					Bounds.Center.z + (Index & 4 ? Bounds.Extents.z : -Bounds.Extents.z)
				};
				XMStoreFloat4(&Corners[Index], XMVector3Transform(XMLoadFloat3(&Point), ViewProjection));
			}
			const auto Project = [&](const XMFLOAT4& Point)
			{
				return ImVec2(Origin.x + (0.5f + 0.5f * Point.x / Point.w) * Camera->GetWidth(),
					Origin.y + (0.5f - 0.5f * Point.y / Point.w) * Camera->GetHeight());
			};
			const auto IsVisible = [](const XMFLOAT4& Point)
			{
				return Point.w > 0.f && Point.z >= 0.f && Point.z <= Point.w;
			};
			const ImU32 Color = bTrigger ? IM_COL32(80, 230, 180, 195) : IM_COL32(255, 195, 80, 235);
			for (unsigned Index = 0; Index < 8; ++Index)
			{
				for (unsigned Axis = 1; Axis < 8; Axis <<= 1)
				{
					if ((Index & Axis) == 0 && IsVisible(Corners[Index]) && IsVisible(Corners[Index | Axis]))
					{
						Draw->AddLine(Project(Corners[Index]), Project(Corners[Index | Axis]), Color,
							Actor == Selected ? 2.f : 1.f);
					}
				}
			}
		}
		Draw->PopClipRect();
	}

	void DrawLightGlyph(ImDrawList& Draw, ELightType Type, ImVec2 Center, float Scale, ImU32 Color)
	{
		const auto Point = [&](float X, float Y) { return ImVec2(Center.x + X * Scale, Center.y + Y * Scale); };
		const float Stroke = 1.6f * Scale;
		switch (Type)
		{
		case ELightType::DirectionalLight:
			Draw.AddCircle(Center, 3.5f * Scale, Color, 16, Stroke);
			for (int Ray = 0; Ray < 8; ++Ray)
			{
				const float Angle = XM_PIDIV4 * Ray;
				const float X = std::cos(Angle);
				const float Y = std::sin(Angle);
				Draw.AddLine(Point(5.5f * X, 5.5f * Y), Point(8.5f * X, 8.5f * Y), Color, Stroke);
			}
			break;
		case ELightType::PointLight:
			Draw.AddCircle(Point(0.f, -2.f), 4.8f * Scale, Color, 16, Stroke);
			Draw.AddLine(Point(-2.5f, 5.f), Point(2.5f, 5.f), Color, Stroke);
			Draw.AddLine(Point(-1.7f, 8.f), Point(1.7f, 8.f), Color, Stroke);
			break;
		case ELightType::SpotLight:
			Draw.AddTriangle(Point(0.f, -7.f), Point(7.f, 7.f), Point(-7.f, 7.f), Color, Stroke);
			Draw.AddLine(Point(-2.5f, 2.f), Point(2.5f, 2.f), Color, Stroke);
			break;
		case ELightType::RectLight:
			Draw.AddRect(Point(-7.f, -5.f), Point(7.f, 5.f), Color, Scale, 0, Stroke);
			Draw.AddLine(Point(-4.f, -1.7f), Point(4.f, -1.7f), Color, Stroke);
			Draw.AddLine(Point(-4.f, 1.7f), Point(4.f, 1.7f), Color, Stroke);
			break;
		}
	}

	struct FPerformanceRow
	{
		const char* Label = nullptr;
		char Value[48] = "--";
	};

	void FormatMilliseconds(FPerformanceRow& Row, double Milliseconds, bool bAvailable)
	{
		if (bAvailable)
		{
			std::snprintf(Row.Value, sizeof(Row.Value), "%.2f ms", Milliseconds);
		}
	}

	void DrawViewportPerformance(const ImGuiDockNode& SceneNode, bool bShowDetails)
	{
		const auto* Engine = IDirectXDeviceInterfece{}.GetEngine();
		const auto* Renderer = Engine ? Engine->GetRenderingEngine() : nullptr;
		if (!Renderer || !SceneNode.IsEmpty())
		{
			return;
		}

		const auto& Performance = Renderer->GetFramePerformance();
		FPerformanceRow Rows[] = {
			{ "FPS" }, { "CPU render" }, { "GPU scene" }, { "Frame P95" },
			{ "GPU prep / SSAO" }, { "GPU shadows" }, { "GPU reflections" },
			{ "GPU main scene" }, { "GPU tone map" }, { "GPU editor" },
			{ "Scene draw calls" }, { "Scene triangles" }, { "Local memory" }
		};
		if (Performance.FramesPerSecond > 0.0)
		{
			std::snprintf(Rows[0].Value, sizeof(Rows[0].Value), "%.0f", Performance.FramesPerSecond);
		}
		FormatMilliseconds(Rows[1], Performance.CpuRenderMilliseconds, Performance.CpuRenderMilliseconds > 0.0);
		FormatMilliseconds(Rows[2], Performance.GpuSceneMilliseconds, Performance.bGpuTimingAvailable);
		FormatMilliseconds(Rows[3], Performance.P95FrameMilliseconds, Performance.P95FrameMilliseconds > 0.0);
		const float LineHeight = ImGui::GetTextLineHeight();
		const float Scale = LineHeight / 13.f;
		const float Margin = 14.f * Scale;
		const float Padding = 9.f * Scale;
		const float RowHeight = LineHeight + 3.f * Scale;
		constexpr int CompactRows = 4;
		const float SectionGap = 7.f * Scale;
		const float ExpandedHeight = IM_ARRAYSIZE(Rows) * RowHeight + 2.f * SectionGap + 2.f * Padding;
		const bool bExpanded = bShowDetails &&
			SceneNode.Size.x >= 280.f * Scale + 2.f * Margin && SceneNode.Size.y >= ExpandedHeight + 2.f * Margin;
		const int RowCount = bExpanded ? IM_ARRAYSIZE(Rows) : CompactRows;
		const float Width = (bExpanded ? 280.f : 170.f) * Scale;
		const float Height = bExpanded ? ExpandedHeight : CompactRows * RowHeight + 2.f * Padding;
		if (SceneNode.Size.x < Width + 2.f * Margin || SceneNode.Size.y < Height + 2.f * Margin)
		{
			return;
		}
		if (bExpanded)
		{
			FormatMilliseconds(Rows[4], Performance.GpuPreparationMilliseconds, Performance.bGpuTimingAvailable);
			FormatMilliseconds(Rows[5], Performance.GpuShadowsMilliseconds, Performance.bGpuTimingAvailable);
			FormatMilliseconds(Rows[6], Performance.GpuReflectionsMilliseconds, Performance.bGpuTimingAvailable);
			FormatMilliseconds(Rows[7], Performance.GpuMainSceneMilliseconds, Performance.bGpuTimingAvailable);
			FormatMilliseconds(Rows[8], Performance.GpuToneMapMilliseconds, Performance.bGpuTimingAvailable);
			FormatMilliseconds(Rows[9], Performance.GpuEditorMilliseconds, Performance.bGpuTimingAvailable);
			if (Performance.CpuRenderMilliseconds > 0.0)
			{
				std::snprintf(Rows[10].Value, sizeof(Rows[10].Value), "%llu", static_cast<unsigned long long>(Performance.SceneDrawCalls));
				std::snprintf(Rows[11].Value, sizeof(Rows[11].Value), "%llu", static_cast<unsigned long long>(Performance.SceneTriangles));
			}
			if (Performance.bVideoMemoryAvailable)
			{
				constexpr double BytesPerMiB = 1024.0 * 1024.0;
				std::snprintf(Rows[12].Value, sizeof(Rows[12].Value), "%.0f / %.0f MiB",
					Performance.LocalVideoMemoryUsageBytes / BytesPerMiB, Performance.LocalVideoMemoryBudgetBytes / BytesPerMiB);
			}
		}

		const ImVec2 TopLeft(SceneNode.Pos.x + SceneNode.Size.x - Margin - Width, SceneNode.Pos.y + Margin);
		const ImVec2 BottomRight(TopLeft.x + Width, TopLeft.y + Height);
		// Draw into the workspace so floating editor windows can cover the HUD and viewport input passes through it.
		ImDrawList* DrawList = ImGui::GetWindowDrawList();
		DrawList->PushClipRect(TopLeft, BottomRight, true);
		DrawList->AddRectFilled(TopLeft, BottomRight, IM_COL32(18, 23, 30, 220), 5.f * Scale);
		float Y = TopLeft.y + Padding;
		for (int Row = 0; Row < RowCount; ++Row)
		{
			if (Row == CompactRows || Row == 10)
			{
				const float LineY = Y + (SectionGap - (RowHeight - LineHeight)) * 0.5f;
				DrawList->AddLine(ImVec2(TopLeft.x + Padding, LineY), ImVec2(BottomRight.x - Padding, LineY),
					IM_COL32(195, 206, 221, 64));
				Y += SectionGap;
			}
			DrawList->AddText(ImVec2(TopLeft.x + Padding, Y), IM_COL32(195, 206, 221, 255), Rows[Row].Label);
			const float ValueWidth = ImGui::CalcTextSize(Rows[Row].Value).x;
			DrawList->AddText(ImVec2(BottomRight.x - Padding - ValueWidth, Y),
				IM_COL32(245, 248, 252, 255), Rows[Row].Value);
			Y += RowHeight;
		}
		DrawList->PopClipRect();
	}
}
#endif

CEditorEngine::CEditorEngine()
	: ToolbarEditor(std::make_shared<FToolbarEditor>(WindowVisibility))
	, LogEditor(std::make_shared<FLogEditor>(WindowVisibility.bLog))
{
	Editors.push_back(ToolbarEditor);
	Editors.push_back(LogEditor);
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
#if EDITOR_ENGINE
	ViewportLightBadgeWorld = nullptr;
	ViewportLightBadges.clear();
#endif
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

void CEditorEngine::InitializeOperationHandles(CWorld& World, bool bBindToEditor)
{
	if (GMoveArrow* InMoveArrow = World.CreateActorObject<GMoveArrow>())
	{
		InMoveArrow->Rename("Move Gizmo");
		InMoveArrow->CreateMesh();
	}

	if (GScalingArrow* InScalingArrow = World.CreateActorObject<GScalingArrow>())
	{
		InScalingArrow->Rename("Scale Gizmo");
		InScalingArrow->CreateMesh();
	}

	if (GRotatorArrow* InRotatorArrow = World.CreateActorObject<GRotatorArrow>())
	{
		InRotatorArrow->Rename("Rotate Gizmo");
		InRotatorArrow->CreateMesh();
	}
	if (bBindToEditor)
	{
		BindLevelOperationHandles(World);
	}
}

void CEditorEngine::BindLevelOperationHandles(CWorld& World)
{
	for (auto* Actor : World.GetActors())
	{
		if (auto* Handle = dynamic_cast<GMoveArrow*>(Actor))
		{
			MoveArrow = Handle;
		}
		else if (auto* Handle = dynamic_cast<GScalingArrow*>(Actor))
		{
			ScalingArrow = Handle;
		}
		else if (auto* Handle = dynamic_cast<GRotatorArrow*>(Actor))
		{
			RotatorArrow = Handle;
		}
	}
}

void CEditorEngine::ResetLevelSelection()
{
	ViewportLightBadgeWorld = nullptr;
	ViewportLightBadges.clear();
	auto* Selection = FOperationHandleSelectManage::Get();
	Selection->SetSelectedActor(nullptr);
	Selection->SetSelectedOperationHandle(nullptr);
	bOperationHandleSelect = false;
	MoveArrow = nullptr;
	ScalingArrow = nullptr;
	RotatorArrow = nullptr;
}

const CEditorEngine::FViewportLightBadge* CEditorEngine::FindViewportLightBadge(const ImVec2& Point) const
{
	for (const auto& Badge : ViewportLightBadges)
	{
		const ImRect Bounds(ImVec2(Badge.Center.x - Badge.HalfSize, Badge.Center.y - Badge.HalfSize),
			ImVec2(Badge.Center.x + Badge.HalfSize, Badge.Center.y + Badge.HalfSize));
		if (Bounds.Contains(Point))
		{
			return &Badge;
		}
	}
	return nullptr;
}

bool CEditorEngine::TrySelectViewportLight(int ScreenX, int ScreenY)
{
	const auto* Engine = IDirectXDeviceInterfece{}.GetEngine();
	if (!Engine || !ViewportLightBadgeWorld || Engine->GetWorld() != ViewportLightBadgeWorld ||
		Engine->IsPlaying() || Engine->HasPendingPlayTransition() || !ImGui::GetCurrentContext() ||
		ImGui::GetDragDropPayload() || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
	{
		return false;
	}
	const auto Origin = ImGui::GetMainViewport()->Pos;
	const auto* Badge = FindViewportLightBadge(ImVec2(Origin.x + ScreenX, Origin.y + ScreenY));
	if (!Badge)
	{
		return false;
	}
	const auto& Actors = ViewportLightBadgeWorld->GetActors();
	if (std::find(Actors.begin(), Actors.end(), Badge->Actor) == Actors.end() || Badge->Actor->IsPeriodOfDestruction())
	{
		return false;
	}
	auto* Selection = FOperationHandleSelectManage::Get();
	if ((GetKeyState(VK_CONTROL) & 0x8000) != 0)
	{
		Selection->ToggleSelectedActor(Badge->Actor);
	}
	else
	{
		Selection->SetSelectedActor(Badge->Actor);
	}
	return true;
}

void CEditorEngine::DrawViewportLightBadges(const CWorld& World, const ImVec2& ClipMin, const ImVec2& ClipMax)
{
	const auto* Camera = World.GetCamera();
	if (!Camera || Camera->GetWidth() <= 0 || Camera->GetHeight() <= 0)
	{
		return;
	}
	ViewportLightBadgeWorld = &World;
	const auto ViewProjection = XMLoadFloat4x4(&Camera->ViewMatrix) * XMLoadFloat4x4(&Camera->ProjectMatrix);
	const auto Origin = ImGui::GetMainViewport()->Pos;
	const ImRect SceneBounds(ClipMin, ClipMax);
	const float Scale = ImGui::GetFontSize() / 13.f;
	const float HalfSize = 13.f * Scale;
	const float Step = 30.f * Scale;
	constexpr ImVec2 Offsets[] = {{0, 0}, {-1, 0}, {1, 0}, {0, -1}, {-1, -1}, {1, -1}, {-2, 0}, {2, 0}, {0, 1}};
	auto* Draw = ImGui::GetWindowDrawList();
	Draw->PushClipRect(ClipMin, ClipMax, true);
	const auto* Selected = FOperationHandleSelectManage::Get()->GetSelectedActor();
	const auto MousePosition = ImGui::GetMousePos();
	const bool bCanHover = !ImGui::IsAnyItemActive() && !ImGui::GetDragDropPayload() &&
		!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
	for (auto* Actor : World.GetActors())
	{
		auto* Light = dynamic_cast<GLight*>(Actor);
		const auto* Component = Light ? Light->GetLightComponent() : nullptr;
		if (!Component || !Light->IsLevelActor() || Light->IsPeriodOfDestruction())
		{
			continue;
		}
		XMFLOAT4 ClipPosition;
		XMStoreFloat4(&ClipPosition, XMVector3Transform(XMLoadFloat3(&Light->GetPosition()), ViewProjection));
		if (!(ClipPosition.w > 0.f && ClipPosition.z >= 0.f && ClipPosition.z <= ClipPosition.w))
		{
			continue;
		}
		const ImVec2 Anchor(Origin.x + (0.5f + 0.5f * ClipPosition.x / ClipPosition.w) * Camera->GetWidth(),
			Origin.y + (0.5f - 0.5f * ClipPosition.y / ClipPosition.w) * Camera->GetHeight());
		if (!SceneBounds.Contains(Anchor))
		{
			continue;
		}
		for (const auto& Offset : Offsets)
		{
			const ImVec2 Center(Anchor.x + Offset.x * Step, Anchor.y - HalfSize - 10.f * Scale + Offset.y * Step);
			const ImRect BadgeBounds(ImVec2(Center.x - HalfSize, Center.y - HalfSize), ImVec2(Center.x + HalfSize, Center.y + HalfSize));
			if (!SceneBounds.Contains(BadgeBounds) || std::any_of(ViewportLightBadges.begin(), ViewportLightBadges.end(), [&](const auto& Other)
				{
					return std::abs(Other.Center.x - Center.x) < Step && std::abs(Other.Center.y - Center.y) < Step;
				}))
			{
				continue;
			}

			ViewportLightBadges.push_back({ Light, Center, HalfSize });
			const bool bSelected = Light == Selected;
			const bool bHovered = bCanHover && BadgeBounds.Contains(MousePosition);
			const ImU32 Accent = bSelected ? IM_COL32(255, 196, 93, 255) :
				bHovered ? IM_COL32(235, 252, 255, 255) : IM_COL32(151, 216, 227, 255);
			Draw->AddLine(Anchor, Center, IM_COL32(151, 171, 178, 170), Scale);
			Draw->AddRectFilled(BadgeBounds.Min, BadgeBounds.Max,
				bHovered ? IM_COL32(35, 64, 77, 255) : IM_COL32(22, 31, 41, 245), 5.f * Scale);
			Draw->AddRect(BadgeBounds.Min, BadgeBounds.Max, Accent, 5.f * Scale, 0, (bSelected ? 2.f : 1.f) * Scale);
			DrawLightGlyph(*Draw, Component->GetLightType(), Center, Scale, Accent);
			if (bHovered)
			{
				ImGui::SetTooltip("%s", Light->GetName().c_str());
			}
			break;
		}
	}
	Draw->PopClipRect();
}

void CEditorEngine::ReportLevelSwitchError(std::string Error)
{
	LevelEditor::ReportSwitchError(std::move(Error));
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

#if EDITOR_ENGINE
	auto* Engine = IDirectXDeviceInterfece{}.GetEngine();
	if (Engine && Engine->IsPlaying())
	{
		AssetPreviewEditor::StopAudio();
		ToolbarEditor->DrawEditor(DeltaTime);
		LogEditor->DrawEditor(DeltaTime);
		DrawPausedPanel("OutLine", WindowVisibility.bOutLine);
		DrawPausedPanel("DetailsEditor", WindowVisibility.bDetails);
		DrawPausedPanel("Browse Editor", WindowVisibility.bBrowse);
		DrawPausedPanel("Place Actors", WindowVisibility.bPlaceActors);
		return;
	}
	if (Engine && (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsAnyItemActive() ||
		ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false)))
	{
		Engine->BeginEditorChange();
	}
#endif

	for (auto& Tmp : Editors)
	{
		Tmp->DrawEditor(DeltaTime);
	}
	DrawPlaceActorsPanel(WindowVisibility.bPlaceActors);

	BlueprintEditorSelected::Tick(DeltaTime);
	AssetPreviewEditor::Draw(DeltaTime);
	MaterialEditor::Draw(DeltaTime);
#if EDITOR_ENGINE
	if (Engine && !ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsAnyItemActive())
	{
		Engine->FinishEditorChange();
	}
#endif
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
#if EDITOR_ENGINE
	ViewportLightBadgeWorld = nullptr;
	ViewportLightBadges.clear();
#endif
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	ImVec2 ScenePosition = Viewport->WorkPos;
	ImVec2 SceneSize = Viewport->WorkSize;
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
			ImGuiID OutlinePanel = ImGui::DockBuilderSplitNode(ScenePanel, ImGuiDir_Left, OutlineWidth, nullptr, &ScenePanel);
			const ImGuiID DetailsPanel = ImGui::DockBuilderSplitNode(ScenePanel, ImGuiDir_Right, DetailsWidth, nullptr, &ScenePanel);
			const ImGuiID PlaceActorsPanel = ImGui::DockBuilderSplitNode(OutlinePanel, ImGuiDir_Down, 0.36f, nullptr, &OutlinePanel);
			ImGui::DockBuilderDockWindow("Place Actors", PlaceActorsPanel);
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
		auto* Engine = IDirectXDeviceInterfece{}.GetEngine();
		const auto* SceneNode = ImGui::DockBuilderGetCentralNode(WorkspaceDockId);
		if (SceneNode)
		{
			if (SceneNode->Size.x > 0.f && SceneNode->Size.y > 0.f)
			{
				ScenePosition = SceneNode->Pos;
				SceneSize = SceneNode->Size;
			}
			if (!Engine || !Engine->IsPlaying())
			{
				DrawViewportPerformance(*SceneNode, WindowVisibility.bPerformanceDetails);
			}
			if (Engine && !Engine->IsPlaying() && !Engine->HasPendingPlayTransition())
			{
				HandleActorPlacementDrop(*SceneNode, *Engine);
				if (const auto* World = Engine->GetWorld(); World && SceneNode->IsEmpty())
				{
					const ImVec2 SceneEnd(ScenePosition.x + SceneSize.x, ScenePosition.y + SceneSize.y);
					DrawViewportCollisionBoxes(*World, ScenePosition, SceneEnd);
					DrawViewportLightBadges(*World, ScenePosition, SceneEnd);
				}
			}
		}
#endif
		if (ImGui::GetFrameCount() == 1)
		{
			Engine_Log("Editor workspace: %.0f x %.0f (%s layout).",
				Viewport->WorkSize.x, Viewport->WorkSize.y, bCreateDefaultLayout ? "default" : "saved");
		}
	}

	ImGui::End();
#if EDITOR_ENGINE
	SceneViewportRect = {
		std::lround(ScenePosition.x - Viewport->Pos.x), std::lround(ScenePosition.y - Viewport->Pos.y),
		std::lround(ScenePosition.x + SceneSize.x - Viewport->Pos.x),
		std::lround(ScenePosition.y + SceneSize.y - Viewport->Pos.y)
	};
#endif
	ToolbarEditor->DrawViewportPlayControls(ScenePosition, SceneSize);
}
