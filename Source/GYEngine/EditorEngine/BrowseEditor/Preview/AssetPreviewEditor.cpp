#include "AssetPreviewEditor.h"
#include "MeshAssetPreviewData.h"
#include "MeshAssetPreviewRenderer.h"
#include "PrefabAssetPreview.h"
#include "TextureAssetPreview.h"
#include "WaveAssetPreview.h"
#include "../Core/AssetFileDirectory.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <filesystem>
#include <list>

namespace
{
	struct FAssetPreviewTab
	{
		FBrowserAssetEntry Asset;
		std::wstring PathKey;
		std::string Label;
		std::unique_ptr<FTextureAssetPreview> Texture;
		std::unique_ptr<FMeshAssetPreviewData> Mesh;
		std::unique_ptr<FWaveAssetPreview> Wave;
		std::unique_ptr<FPrefabAssetPreview> Prefab;
		std::string LoadError;
		std::string DrawError;
		bool bOpen = true;
		bool bSelect = true;
		bool bTriedLoad = false;
		bool bPlaying = true;
		bool bShowSkeleton = true;
		unsigned Face = 0;
		unsigned Clip = 0;
		int SelectedBone = -1;
		float TimeSeconds = 0.f;
		float TextureZoom = 1.f;
		float OrbitZoom = 1.f;
		float Yaw = 0.42f;
		float Pitch = 0.23f;
		XMFLOAT3 Center{ 0.f, 0.f, 0.f };
		float Radius = 1.f;
	};

	std::list<FAssetPreviewTab> Tabs;
	std::unique_ptr<FMeshAssetPreviewRenderer> MeshRenderer;
	D3D12_CPU_DESCRIPTOR_HANDLE PreviewCpuSrv{};
	D3D12_GPU_DESCRIPTOR_HANDLE PreviewGpuSrv{};
	unsigned NextTabId = 0;
	bool bWindowOpen = false;
	bool bFocusRequested = false;

	bool FrameMesh(FAssetPreviewTab& Tab)
	{
		const auto& Vertices = Tab.Mesh->GetVertices();
		XMVECTOR Min = XMLoadFloat3(&Vertices.front().Position);
		XMVECTOR Max = Min;
		for (const auto& Vertex : Vertices)
		{
			const XMVECTOR Point = XMLoadFloat3(&Vertex.Position);
			Min = XMVectorMin(Min, Point);
			Max = XMVectorMax(Max, Point);
		}
		XMStoreFloat3(&Tab.Center, (Min + Max) * 0.5f);
		Tab.Radius = (std::max)(XMVectorGetX(XMVector3Length((Max - Min) * 0.5f)), 0.001f);
		return std::isfinite(Tab.Radius) && std::isfinite(Tab.Center.x) &&
			std::isfinite(Tab.Center.y) && std::isfinite(Tab.Center.z);
	}

	void LoadTab(FAssetPreviewTab& Tab)
	{
		Tab.bTriedLoad = true;
		try
		{
			if (Tab.Asset.Kind == EBrowserAssetKind::Wave)
			{
				auto Wave = std::make_unique<FWaveAssetPreview>();
				if (Wave->Load(Tab.Asset.GetFilePath(), Tab.LoadError))
				{
					Tab.Wave = std::move(Wave);
				}
			}
			else if (Tab.Asset.Kind == EBrowserAssetKind::Prefab)
			{
				auto Prefab = std::make_unique<FPrefabAssetPreview>();
				if (Prefab->Load(Tab.Asset.GetFilePath(), Tab.LoadError))
				{
					Tab.Prefab = std::move(Prefab);
				}
			}
			else if (Tab.Asset.Type == ImportedAsset::EType::Dds)
			{
				auto Texture = std::make_unique<FTextureAssetPreview>();
				if (Texture->Load(Tab.Asset.Path, Tab.LoadError))
				{
					Tab.Texture = std::move(Texture);
				}
			}
			else
			{
				auto Mesh = std::make_unique<FMeshAssetPreviewData>();
				if (Mesh->Load(Tab.Asset.Path, Tab.Asset.Type, Tab.LoadError) && !Mesh->GetVertices().empty())
				{
					Tab.Mesh = std::move(Mesh);
					if (!FrameMesh(Tab))
					{
						Tab.Mesh.reset();
						Tab.LoadError = "The mesh bounds are too large to preview.";
					}
				}
			}
		}
		catch (const std::exception&)
		{
			Tab.LoadError = "Could not load preview data.";
		}
		if (!Tab.Texture && !Tab.Mesh && !Tab.Wave && !Tab.Prefab && Tab.LoadError.empty())
		{
			Tab.LoadError = "Could not open this asset for preview.";
		}
	}

	void DrawCheckerboard(ImDrawList* DrawList, ImVec2 Min, ImVec2 Max)
	{
		constexpr float CellSize = 12.f;
		const ImVec2 ClipMin = DrawList->GetClipRectMin();
		const ImVec2 ClipMax = DrawList->GetClipRectMax();
		const int FirstRow = (std::max)(0, static_cast<int>(std::floor((ClipMin.y - Min.y) / CellSize)));
		const int FirstColumn = (std::max)(0, static_cast<int>(std::floor((ClipMin.x - Min.x) / CellSize)));
		for (int Row = FirstRow; Min.y + Row * CellSize < (std::min)(Max.y, ClipMax.y); ++Row)
		{
			const float Y = Min.y + Row * CellSize;
			for (int Column = FirstColumn; Min.x + Column * CellSize < (std::min)(Max.x, ClipMax.x); ++Column)
			{
				const float X = Min.x + Column * CellSize;
				DrawList->AddRectFilled(ImVec2(X, Y), ImVec2((std::min)(X + CellSize, Max.x), (std::min)(Y + CellSize, Max.y)),
					(Column + Row) % 2 == 0 ? IM_COL32(63, 65, 71, 255) : IM_COL32(89, 91, 97, 255));
			}
		}
	}

	void DrawTexture(FAssetPreviewTab& Tab)
	{
		ImGui::Text("Texture  %u x %u", Tab.Texture->GetWidth(), Tab.Texture->GetHeight());
		if (Tab.Texture->IsCube())
		{
			static const char* Faces[] = { "+X", "-X", "+Y", "-Y", "+Z", "-Z" };
			int Face = static_cast<int>(Tab.Face);
			ImGui::SameLine();
			ImGui::SetNextItemWidth(100.f);
			if (ImGui::Combo("Face", &Face, Faces, IM_ARRAYSIZE(Faces)))
			{
				Tab.Face = static_cast<unsigned>(Face);
			}
		}
		ImGui::SetNextItemWidth(155.f);
		ImGui::SliderFloat("Zoom", &Tab.TextureZoom, 0.25f, 4.f, "%.2fx");
		ImGui::SameLine();
		if (ImGui::Button("Fit"))
		{
			Tab.TextureZoom = 1.f;
		}
		if (!Tab.Texture->ShowFace(Tab.Face, PreviewCpuSrv, Tab.DrawError))
		{
			ImGui::TextWrapped("%s", Tab.DrawError.c_str());
			return;
		}

		if (ImGui::BeginChild("Texture pixels", ImVec2(0.f, 0.f), true, ImGuiWindowFlags_HorizontalScrollbar))
		{
			const ImVec2 Available = ImGui::GetContentRegionAvail();
			const float Width = static_cast<float>(Tab.Texture->GetWidth());
			const float Height = static_cast<float>(Tab.Texture->GetHeight());
			const float Fit = (std::max)(0.001f, (std::min)(Available.x / Width, Available.y / Height));
			const ImVec2 Size(Width * Fit * Tab.TextureZoom, Height * Fit * Tab.TextureZoom);
			ImVec2 Cursor = ImGui::GetCursorPos();
			Cursor.x += (std::max)(0.f, (Available.x - Size.x) * 0.5f);
			Cursor.y += (std::max)(0.f, (Available.y - Size.y) * 0.5f);
			ImGui::SetCursorPos(Cursor);
			const ImVec2 Min = ImGui::GetCursorScreenPos();
			DrawCheckerboard(ImGui::GetWindowDrawList(), Min, ImVec2(Min.x + Size.x, Min.y + Size.y));
			ImGui::Image(reinterpret_cast<ImTextureID>(PreviewGpuSrv.ptr), Size);
		}
		ImGui::EndChild();
	}

	void DrawAnimationControls(FAssetPreviewTab& Tab, float DeltaTime)
	{
		const auto& Clips = Tab.Mesh->GetClipNames();
		if (Clips.empty())
		{
			return;
		}
		if (ImGui::Button(Tab.bPlaying ? "Pause" : "Play"))
		{
			Tab.bPlaying = !Tab.bPlaying;
		}
		ImGui::SameLine();
		ImGui::SetNextItemWidth(145.f);
		bool bSample = false;
		if (ImGui::BeginCombo("Clip", Clips[Tab.Clip].c_str()))
		{
			for (unsigned Index = 0; Index < Clips.size(); ++Index)
			{
				if (ImGui::Selectable(Clips[Index].c_str(), Tab.Clip == Index))
				{
					Tab.Clip = Index;
					Tab.TimeSeconds = 0.f;
					bSample = true;
				}
			}
			ImGui::EndCombo();
		}

		const float Duration = Tab.Mesh->GetDuration(Tab.Clip);
		ImGui::SetNextItemWidth(-1.f);
		if (ImGui::SliderFloat("##Time seconds", &Tab.TimeSeconds, 0.f, Duration, "%.2f s"))
		{
			Tab.bPlaying = false;
			bSample = true;
		}
		if (Tab.bPlaying && Duration > 0.f && std::isfinite(DeltaTime) && DeltaTime > 0.f)
		{
			Tab.TimeSeconds = std::fmod(Tab.TimeSeconds + DeltaTime, Duration);
			bSample = true;
		}
		if (bSample)
		{
			Tab.Mesh->SamplePose(Tab.Clip, Tab.TimeSeconds);
		}
	}

	XMFLOAT4X4 ComputeViewProjection(const FAssetPreviewTab& Tab, float Aspect)
	{
		const XMVECTOR Center = XMLoadFloat3(&Tab.Center);
		const float CosPitch = std::cos(Tab.Pitch);
		const XMVECTOR Direction = XMVectorSet(std::sin(Tab.Yaw) * CosPitch, std::sin(Tab.Pitch),
			-std::cos(Tab.Yaw) * CosPitch, 0.f);
		const float Distance = 2.9f * Tab.Radius * Tab.OrbitZoom / (std::min)(1.f, Aspect);
		const auto View = XMMatrixLookAtLH(Center + Direction * Distance, Center, XMVectorSet(0.f, 1.f, 0.f, 0.f));
		const auto Projection = XMMatrixPerspectiveFovLH(XMConvertToRadians(45.f), Aspect,
			Tab.Radius * 0.01f, Distance + Tab.Radius * 8.f);
		XMFLOAT4X4 Matrix;
		XMStoreFloat4x4(&Matrix, View * Projection);
		return Matrix;
	}

	void DrawBoneOverlay(FAssetPreviewTab& Tab, const XMFLOAT4X4& Camera, ImVec2 Min, ImVec2 Size, bool bPick)
	{
		const auto& Positions = Tab.Mesh->GetBonePositions();
		const auto& Parents = Tab.Mesh->GetBoneParents();
		const auto Transform = XMLoadFloat4x4(&Camera);
		std::vector<ImVec2> Projected(Positions.size());
		std::vector<bool> Visible(Positions.size(), false);
		float Closest = 100.f;
		const auto Mouse = ImGui::GetIO().MousePos;
		for (size_t Index = 0; Index < Positions.size(); ++Index)
		{
			const auto Clip = XMVector4Transform(XMVectorSetW(XMLoadFloat3(&Positions[Index]), 1.f), Transform);
			const float W = XMVectorGetW(Clip);
			if (W <= 0.f || !std::isfinite(W) || !std::isfinite(XMVectorGetX(Clip)) || !std::isfinite(XMVectorGetY(Clip)))
			{
				continue;
			}
			auto& Point = Projected[Index];
			Point = ImVec2(Min.x + Size.x * (0.5f + XMVectorGetX(Clip) * (0.5f / W)),
				Min.y + Size.y * (0.5f - XMVectorGetY(Clip) * (0.5f / W)));
			Visible[Index] = true;
			const float DX = Mouse.x - Point.x;
			const float DY = Mouse.y - Point.y;
			const float Distance = DX * DX + DY * DY;
			if (bPick && Distance < Closest)
			{
				Closest = Distance;
				Tab.SelectedBone = static_cast<int>(Index);
			}
		}

		auto* DrawList = ImGui::GetWindowDrawList();
		DrawList->PushClipRect(Min, ImVec2(Min.x + Size.x, Min.y + Size.y), true);
		for (size_t Index = 0; Index < Positions.size(); ++Index)
		{
			if (!Visible[Index])
			{
				continue;
			}
			const int Parent = Parents[Index];
			const bool bSelected = static_cast<int>(Index) == Tab.SelectedBone;
			if (Parent >= 0 && Visible[Parent])
			{
				const bool bHighlightLine = bSelected || Parent == Tab.SelectedBone;
				DrawList->AddLine(Projected[Parent], Projected[Index],
					bHighlightLine ? IM_COL32(255, 197, 84, 255) : IM_COL32(86, 208, 247, 230),
					bHighlightLine ? 3.f : 1.8f);
			}
			DrawList->AddCircleFilled(Projected[Index], bSelected ? 5.f : 3.4f,
				bSelected ? IM_COL32(255, 197, 84, 255) : IM_COL32(213, 245, 255, 255));
		}
		DrawList->PopClipRect();
	}

	void DrawBoneTree(FAssetPreviewTab& Tab, int Parent)
	{
		const auto& Parents = Tab.Mesh->GetBoneParents();
		const auto& Names = Tab.Mesh->GetBoneNames();
		for (size_t Index = 0; Index < Parents.size(); ++Index)
		{
			if (Parents[Index] != Parent)
			{
				continue;
			}
			const int Bone = static_cast<int>(Index);
			const bool bLeaf = std::find(Parents.begin(), Parents.end(), Bone) == Parents.end();
			ImGui::PushID(Bone);
			ImGuiTreeNodeFlags Flags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_OpenOnArrow |
				ImGuiTreeNodeFlags_DefaultOpen | (bLeaf ? ImGuiTreeNodeFlags_Leaf : 0);
			if (Tab.SelectedBone == Bone)
			{
				Flags |= ImGuiTreeNodeFlags_Selected;
			}
			const bool bExpanded = ImGui::TreeNodeEx("Bone", Flags, "%s", Names[Index].c_str());
			if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
			{
				Tab.SelectedBone = Bone;
				Tab.bShowSkeleton = true;
			}
			if (bExpanded)
			{
				if (!bLeaf)
				{
					DrawBoneTree(Tab, Bone);
				}
				ImGui::TreePop();
			}
			ImGui::PopID();
		}
	}

	void DrawMeshViewport(FAssetPreviewTab& Tab)
	{
		const ImVec2 Size = ImGui::GetContentRegionAvail();
		if (Size.x < 4.f || Size.y < 4.f)
		{
			return;
		}
		const ImVec2 Min = ImGui::GetCursorScreenPos();
		ImGui::InvisibleButton("Orbit", Size);
		const bool bHover = ImGui::IsItemHovered();
		if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
		{
			const auto Delta = ImGui::GetIO().MouseDelta;
			Tab.Yaw -= Delta.x * 0.012f;
			Tab.Pitch = std::clamp(Tab.Pitch + Delta.y * 0.012f, -1.45f, 1.45f);
		}
		if (bHover)
		{
			Tab.OrbitZoom = std::clamp(Tab.OrbitZoom * std::exp(-0.16f * ImGui::GetIO().MouseWheel), 0.42f, 5.f);
		}
		const auto Camera = ComputeViewProjection(Tab, Size.x / Size.y);
		const float DisplayScale = (std::min)(1.f, 1536.f / (std::max)(Size.x, Size.y));
		const auto RenderWidth = (std::max)(1u, static_cast<unsigned>(Size.x * DisplayScale));
		const auto RenderHeight = (std::max)(1u, static_cast<unsigned>(Size.y * DisplayScale));
		if (!MeshRenderer)
		{
			MeshRenderer = std::make_unique<FMeshAssetPreviewRenderer>();
		}
		if (!MeshRenderer->Draw(Tab.Mesh->GetVertices(), Tab.Mesh->GetIndices(), Camera, RenderWidth, RenderHeight,
			PreviewCpuSrv, Tab.DrawError))
		{
			ImGui::GetWindowDrawList()->AddText(Min, IM_COL32(255, 190, 170, 255), Tab.DrawError.c_str());
			return;
		}

		ImGui::GetWindowDrawList()->AddImage(reinterpret_cast<ImTextureID>(PreviewGpuSrv.ptr), Min,
			ImVec2(Min.x + Size.x, Min.y + Size.y));
		if (Tab.bShowSkeleton && !Tab.Mesh->GetBoneNames().empty())
		{
			DrawBoneOverlay(Tab, Camera, Min, Size, bHover && ImGui::IsMouseClicked(ImGuiMouseButton_Left));
		}
	}

	void DrawMesh(FAssetPreviewTab& Tab, float DeltaTime)
	{
		const bool bSkeletal = !Tab.Mesh->GetBoneNames().empty();
		ImGui::TextUnformatted(bSkeletal ? "Skeletal Mesh" : "Static Mesh");
		if (ImGui::IsItemHovered())
		{
			ImGui::SetTooltip("Drag to orbit. Scroll to zoom.");
		}
		ImGui::SameLine();
		if (ImGui::Button("Reset View"))
		{
			Tab.Yaw = 0.42f;
			Tab.Pitch = 0.23f;
			Tab.OrbitZoom = 1.f;
		}
		if (bSkeletal)
		{
			ImGui::SameLine();
			ImGui::Checkbox("Skeleton", &Tab.bShowSkeleton);
			DrawAnimationControls(Tab, DeltaTime);
		}

		const float AvailableWidth = ImGui::GetContentRegionAvail().x;
		const float CanvasWidth = bSkeletal ? (std::max)(1.f, AvailableWidth * 0.72f) : 0.f;
		if (ImGui::BeginChild("Mesh viewport", ImVec2(CanvasWidth, 0.f), true, ImGuiWindowFlags_NoScrollbar))
		{
			DrawMeshViewport(Tab);
		}
		ImGui::EndChild();
		if (bSkeletal)
		{
			ImGui::SameLine();
			if (ImGui::BeginChild("Skeleton hierarchy", ImVec2(0.f, 0.f), true))
			{
				DrawBoneTree(Tab, -1);
			}
			ImGui::EndChild();
		}
	}
}

void AssetPreviewEditor::Configure(D3D12_CPU_DESCRIPTOR_HANDLE CpuSrv, D3D12_GPU_DESCRIPTOR_HANDLE GpuSrv)
{
	PreviewCpuSrv = CpuSrv;
	PreviewGpuSrv = GpuSrv;
}

void AssetPreviewEditor::Open(const FBrowserAssetEntry& Asset)
{
	const bool bLoosePreview = Asset.Kind == EBrowserAssetKind::Wave || Asset.Kind == EBrowserAssetKind::Prefab;
	const bool bPackagedPreview = Asset.Kind == EBrowserAssetKind::Package &&
		(Asset.Type == ImportedAsset::EType::Dds || Asset.Type == ImportedAsset::EType::Obj ||
			Asset.Type == ImportedAsset::EType::Fbx);
	if (!bLoosePreview && !bPackagedPreview)
	{
		return;
	}

	const auto NativePath = Asset.GetFilePath().lexically_normal();
	const auto Tab = std::find_if(Tabs.begin(), Tabs.end(), [&NativePath](const FAssetPreviewTab& Entry)
	{
		return Entry.bOpen && CompareStringOrdinal(Entry.PathKey.c_str(), -1, NativePath.c_str(), -1, TRUE) == CSTR_EQUAL;
	});
	for (auto& Entry : Tabs)
	{
		Entry.bSelect = false;
	}
	if (Tab != Tabs.end())
	{
		Tab->bSelect = true;
	}
	else
	{
		auto& Entry = Tabs.emplace_back();
		Entry.Asset = Asset;
		Entry.PathKey = NativePath.native();
		Entry.Label = NativePath.filename().u8string() + "###Asset_" + std::to_string(++NextTabId);
	}
	bWindowOpen = true;
	bFocusRequested = true;
}

void AssetPreviewEditor::Draw(float DeltaTime)
{
	Tabs.remove_if([](const FAssetPreviewTab& Tab) { return !Tab.bOpen; });
	if (!bWindowOpen || Tabs.empty())
	{
		Tabs.clear();
		MeshRenderer.reset();
		return;
	}

	const auto WorkSize = ImGui::GetMainViewport()->WorkSize;
	ImGui::SetNextWindowSize(ImVec2(WorkSize.x * 0.46f, WorkSize.y * 0.57f), ImGuiCond_FirstUseEver);
	if (bFocusRequested)
	{
		ImGui::SetNextWindowFocus();
		bFocusRequested = false;
	}
	FWaveAssetPreview* ActiveWave = nullptr;
	if (ImGui::Begin("Asset Preview", &bWindowOpen) && ImGui::BeginTabBar("Open assets"))
	{
		for (auto& Tab : Tabs)
		{
			const ImGuiTabItemFlags Flags = Tab.bSelect ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
			Tab.bSelect = false;
			if (!ImGui::BeginTabItem(Tab.Label.c_str(), &Tab.bOpen, Flags))
			{
				continue;
			}

			if (!Tab.bTriedLoad)
			{
				LoadTab(Tab);
			}
			if (!Tab.LoadError.empty())
			{
				ImGui::TextWrapped("%s", Tab.LoadError.c_str());
			}
			else if (Tab.Texture)
			{
				DrawTexture(Tab);
			}
			else if (Tab.Mesh)
			{
				DrawMesh(Tab, DeltaTime);
			}
			else if (Tab.Wave && Tab.bOpen && bWindowOpen)
			{
				ActiveWave = Tab.Wave.get();
				Tab.Wave->Draw();
			}
			else if (Tab.Prefab)
			{
				Tab.Prefab->Draw();
			}
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
	ImGui::End();
	for (auto& Tab : Tabs)
	{
		if (Tab.Wave && Tab.Wave.get() != ActiveWave)
		{
			Tab.Wave->Stop();
		}
	}
}

void AssetPreviewEditor::StopAudio()
{
	for (auto& Tab : Tabs)
	{
		if (Tab.Wave)
		{
			Tab.Wave->Stop();
		}
	}
}

void AssetPreviewEditor::Shutdown()
{
	Tabs.clear();
	MeshRenderer.reset();
	PreviewCpuSrv = {};
	PreviewGpuSrv = {};
	bWindowOpen = false;
	bFocusRequested = false;
}
