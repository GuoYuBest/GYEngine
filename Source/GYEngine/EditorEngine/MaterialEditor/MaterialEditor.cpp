#include "MaterialEditor.h"

#include "../BrowseEditor/Core/AssetFileDirectory.h"
#include "../BrowseEditor/Preview/MeshAssetPreviewRenderer.h"
#include "../BrowseEditor/Preview/TextureAssetPreview.h"
#include "../Core/EditorCommon.h"
#include "../../Common/OperationHandleSelectManage.h"
#include "../../Engine/Actor/Core/ActorObject.h"
#include "Core/MaterialAsset.h"
#include "imgui_internal.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <filesystem>
#include <list>

namespace fs = std::filesystem;

namespace
{
	struct FMaterialDocument
	{
		fs::path Path;
		std::string Label;
		FMaterialAssetData Data;
		FMaterialAssetData SavedData;
		std::string LoadError;
		std::string Status;
		bool bLoaded = false;
		bool bStatusError = false;

		bool IsDirty() const
		{
			return bLoaded && (Data.BaseColor != SavedData.BaseColor || Data.Roughness != SavedData.Roughness ||
				Data.Metallic != SavedData.Metallic || Data.BaseColorTexture != SavedData.BaseColorTexture ||
				Data.NormalTexture != SavedData.NormalTexture);
		}

		void Load()
		{
			Status.clear();
			bLoaded = MaterialAsset::Load(Path, Data, LoadError);
			if (bLoaded)
			{
				SavedData = Data;
			}
		}
	};

	struct FTextureBinding
	{
		D3D12_CPU_DESCRIPTOR_HANDLE CpuSrv{};
		D3D12_GPU_DESCRIPTOR_HANDLE GpuSrv{};
		std::string Key;
		std::string Error;
		std::unique_ptr<FTextureAssetPreview> Texture;
		bool bLoaded = false;
		bool bNeedsSrgbDecode = false;
	};

	constexpr float DefaultYaw = 0.4f;
	constexpr float DefaultPitch = 0.22f;
	constexpr float DefaultDistance = 3.8f;

	std::list<FMaterialDocument> Documents;
	FMaterialDocument* RequestedDocument = nullptr;
	std::vector<std::string> TextureOptions;
	const FMaterialAssetData DefaultMaterial;
	std::unique_ptr<FMeshAssetPreviewRenderer> Renderer;
	FTextureBinding BaseColorBinding;
	FTextureBinding NormalBinding;
	D3D12_CPU_DESCRIPTOR_HANDLE PreviewCpuSrv{};
	D3D12_GPU_DESCRIPTOR_HANDLE PreviewGpuSrv{};
	unsigned NextDocumentId = 0;
	float Yaw = DefaultYaw;
	float Pitch = DefaultPitch;
	float Distance = DefaultDistance;
	bool bEditorOpen = false;
	bool bFocusEditor = false;

	auto FindDocument(const fs::path& AssetPath)
	{
		return std::find_if(Documents.begin(), Documents.end(), [&AssetPath](const FMaterialDocument& Document)
		{
			return CompareStringOrdinal(AssetPath.c_str(), -1, Document.Path.c_str(), -1, TRUE) == CSTR_EQUAL;
		});
	}

	void DrawError(const std::string& Error)
	{
		ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 175, 140, 255));
		ImGui::TextWrapped("%s", Error.c_str());
		ImGui::PopStyleColor();
	}

	void CollectTextureOptions(const FFileDirectory& Directory, const fs::path& Root)
	{
		for (const auto& Asset : Directory.Assets)
		{
			if (Asset.Type == ImportedAsset::EType::Dds)
			{
				TextureOptions.push_back(fs::path(Asset.Path).lexically_relative(Root).generic_string());
			}
		}
		for (const auto& Child : Directory.Directorys)
		{
			CollectTextureOptions(*Child, Root);
		}
	}

	void RefreshTextureOptions()
	{
		TextureOptions.clear();
		const auto Content = FEnginePathHelper::GetEngineContentPath();
		if (const auto Directory = FFileDirectory::Scan(Content))
		{
			CollectTextureOptions(*Directory, fs::path(Directory->FileDirectory).parent_path());
			std::sort(TextureOptions.begin(), TextureOptions.end());
		}
	}

	fs::path GetTexturePath(const std::string& Key)
	{
		return fs::path(FEnginePathHelper::GetEngineContentPath()) / fs::path(Key);
	}

	bool DrawTexturePicker(const char* Label, const char* WidgetId, std::string& Key, std::string& Error)
	{
		const auto PreviewLabel = Key.empty() ? std::string("None") : fs::path(Key).generic_u8string();
		ImGui::TextUnformatted(Label);
		if (!ImGui::BeginCombo(WidgetId, PreviewLabel.c_str(), ImGuiComboFlags_HeightLarge))
		{
			return false;
		}
		if (ImGui::IsWindowAppearing())
		{
			RefreshTextureOptions();
		}
		bool bChanged = false;
		if (ImGui::Selectable("None", Key.empty()) && !Key.empty())
		{
			Key.clear();
			bChanged = true;
		}
		for (const auto& Option : TextureOptions)
		{
			const auto LabelUtf8 = fs::path(Option).generic_u8string();
			const bool bSelected = Key == Option;
			if (ImGui::Selectable(LabelUtf8.c_str(), bSelected) && !bSelected &&
				ValidateMaterialTextureKey(Label, Option, Error))
			{
				Key = Option;
				bChanged = true;
			}
			if (bSelected)
			{
				ImGui::SetItemDefaultFocus();
			}
		}
		ImGui::EndCombo();
		return bChanged;
	}

	void DrawDocument(FMaterialDocument& Document)
	{
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		ImGui::TextWrapped("%s", Document.Path.generic_u8string().c_str());
		ImGui::PopStyleColor();
		if (!Document.bLoaded)
		{
			DrawError(Document.LoadError);
			if (ImGui::Button("Retry Load"))
			{
				Document.Load();
			}
			return;
		}

		auto& Data = Document.Data;
		const bool bHasBaseColorTexture = !Data.BaseColorTexture.empty();
		ImGui::PushItemWidth(-FLT_MIN);
		ImGui::Spacing();
		ImGui::TextUnformatted("Base Color");
		ImGui::BeginDisabled(bHasBaseColorTexture);
		bool bChanged = ImGui::ColorEdit3("##BaseColor", Data.BaseColor.data(), ImGuiColorEditFlags_Float);
		ImGui::EndDisabled();
		ImGui::TextUnformatted("Roughness");
		bChanged |= ImGui::SliderFloat("##Roughness", &Data.Roughness, 0.f, 1.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
		ImGui::TextUnformatted("Metallic");
		bChanged |= ImGui::SliderFloat("##Metallic", &Data.Metallic, 0.f, 1.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
		std::string PickerError;
		bChanged |= DrawTexturePicker("Base Color Texture", "##BaseColorTexture", Data.BaseColorTexture, PickerError);
		bChanged |= DrawTexturePicker("Normal Texture", "##NormalTexture", Data.NormalTexture, PickerError);
		ImGui::PopItemWidth();
		if (bChanged)
		{
			for (float& Channel : Data.BaseColor)
			{
				Channel = std::clamp(Channel, 0.f, 1.f);
			}
			Document.Status.clear();
		}
		if (!PickerError.empty())
		{
			Document.Status = std::move(PickerError);
			Document.bStatusError = true;
		}

		ImGui::Spacing();
		const auto* ApplyTarget = FOperationHandleSelectManage::Get()->GetSelectedActor();
		if (ApplyTarget)
		{
			ImGui::TextWrapped("Apply target: %s, Slot 0", ApplyTarget->GetName().c_str());
		}
		else
		{
			ImGui::TextDisabled("Apply target: No actor selected");
		}
		ImGui::BeginDisabled(!Document.IsDirty());
		if (ImGui::Button("Save"))
		{
			Document.bStatusError = !ValidateMaterialTextures(Data, Document.Status) ||
				!MaterialAsset::Save(Document.Path, Data, Document.Status);
			if (!Document.bStatusError)
			{
				Document.SavedData = Data;
				const auto World = IDirectXDeviceInterfece{}.GetWorld();
				const size_t UpdatedSlots = World ? RefreshMaterialAssetInWorld(*World, Data, Document.Path) : 0;
				Document.Status = UpdatedSlots == 0 ? "Material saved." :
					"Material saved. Updated " + std::to_string(UpdatedSlots) + (UpdatedSlots == 1 ? " scene slot." : " scene slots.");
			}
		}
		ImGui::EndDisabled();
		const auto& Style = ImGui::GetStyle();
		const float ButtonsWidth = ImGui::CalcTextSize("Save").x + ImGui::CalcTextSize("Apply to Selection").x +
			4.f * Style.FramePadding.x + Style.ItemSpacing.x;
		if (ImGui::GetContentRegionAvail().x >= ButtonsWidth)
		{
			ImGui::SameLine();
		}
		if (ImGui::Button("Apply to Selection"))
		{
			Document.bStatusError = !ApplyMaterialAssetToSelection(Data, Document.Path, Document.Status);
			if (!Document.bStatusError)
			{
				Document.Status = "Applied to Slot 0 of " + ApplyTarget->GetName() + ".";
			}
		}
		if (ImGui::IsItemHovered())
		{
			ImGui::SetTooltip("Apply the current values to the first material slot of the selected opaque mesh.");
		}
		if (!Document.Status.empty())
		{
			if (Document.bStatusError)
			{
				DrawError(Document.Status);
			}
			else
			{
				ImGui::TextUnformatted(Document.Status.c_str());
			}
		}
	}

	void DrawMaterialWorkspace(FMaterialDocument* Document);

	void SetDefaultWindowPlacement()
	{
		const auto* Viewport = ImGui::GetMainViewport();
		const auto WorkSize = Viewport->WorkSize;
		const float Scale = ImGui::GetFontSize() / 13.f;
		const float Width = (std::min)(860.f * Scale, WorkSize.x * 0.94f);
		const float Height = (std::min)(500.f * Scale, WorkSize.y * 0.8f);
		ImGui::SetNextWindowPos(ImVec2(Viewport->WorkPos.x + (WorkSize.x - Width) * 0.5f,
			Viewport->WorkPos.y + (WorkSize.y - Height) * 0.5f),
			ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(Width, Height), ImGuiCond_FirstUseEver);
	}

	void DrawEditorWindow()
	{
		if (!bEditorOpen)
		{
			return;
		}
		if (bFocusEditor)
		{
			ImGui::SetNextWindowFocus();
			bFocusEditor = false;
		}
		SetDefaultWindowPlacement();
		if (ImGui::Begin("Material Editor", &bEditorOpen))
		{
			if (Documents.empty())
			{
				DrawMaterialWorkspace(nullptr);
			}
			else if (ImGui::BeginTabBar("Materials", ImGuiTabBarFlags_FittingPolicyScroll))
			{
				for (auto& Document : Documents)
				{
					ImGuiTabItemFlags Flags = Document.IsDirty() ? ImGuiTabItemFlags_UnsavedDocument : ImGuiTabItemFlags_None;
					if (&Document == RequestedDocument)
					{
						Flags |= ImGuiTabItemFlags_SetSelected;
					}
					if (ImGui::BeginTabItem(Document.Label.c_str(), nullptr, Flags))
					{
						DrawMaterialWorkspace(&Document);
						ImGui::EndTabItem();
					}
				}
				RequestedDocument = nullptr;
				ImGui::EndTabBar();
			}
		}
		ImGui::End();
	}

	void BindNullTexture(D3D12_CPU_DESCRIPTOR_HANDLE Srv)
	{
		const auto Device = IDirectXDeviceInterfece_Struct().GetD3D12Device();
		if (Device && Srv.ptr)
		{
			D3D12_SHADER_RESOURCE_VIEW_DESC Desc{};
			Desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			Desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
			Desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
			Desc.Texture2D.MipLevels = 1;
			Device->CreateShaderResourceView(nullptr, &Desc, Srv);
		}
	}

	bool UpdateTextureBinding(FTextureBinding& Binding, const std::string& Key, bool bReload)
	{
		if (Binding.Key != Key || bReload)
		{
			Binding.Key = Key;
			Binding.Error.clear();
			// The editor waits for the prior frame before recording, so its preview textures can be replaced here.
			Binding.Texture.reset();
			Binding.bLoaded = false;
			Binding.bNeedsSrgbDecode = false;
			BindNullTexture(Binding.CpuSrv);
			if (!Key.empty())
			{
				Binding.Texture = std::make_unique<FTextureAssetPreview>();
				Binding.bLoaded = Binding.Texture->Load(GetTexturePath(Key).string(), Binding.Error, true);
			}
		}
		if (Binding.bLoaded && !Binding.Texture->ShowMaterialTexture(Binding.CpuSrv, Binding.bNeedsSrgbDecode, Binding.Error))
		{
			BindNullTexture(Binding.CpuSrv);
			Binding.bLoaded = false;
		}
		return Binding.bLoaded;
	}

	void DrawViewport(FMaterialPreviewShading& Shading)
	{
		const ImVec2 Size = ImGui::GetContentRegionAvail();
		if (Size.x < 4.f || Size.y < 4.f)
		{
			return;
		}
		const ImVec2 Min = ImGui::GetCursorScreenPos();
		ImGui::InvisibleButton("MaterialOrbit", Size);
		ImGui::SetItemUsingMouseWheel();
		if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
		{
			const auto Delta = ImGui::GetIO().MouseDelta;
			Yaw -= Delta.x * 0.012f;
			Pitch = std::clamp(Pitch + Delta.y * 0.012f, -1.45f, 1.45f);
		}
		if (ImGui::IsItemHovered())
		{
			Distance = std::clamp(Distance * std::exp(-0.16f * ImGui::GetIO().MouseWheel), 2.25f, 12.f);
		}
		const float Aspect = Size.x / Size.y;
		const float CameraDistance = Distance / (std::min)(1.f, Aspect);
		const float CosPitch = std::cos(Pitch);
		Shading.CameraPosition = XMFLOAT3(CameraDistance * std::sin(Yaw) * CosPitch,
			CameraDistance * std::sin(Pitch), -CameraDistance * std::cos(Yaw) * CosPitch);
		const XMMATRIX View = XMMatrixLookAtLH(XMLoadFloat3(&Shading.CameraPosition), XMVectorZero(), XMVectorSet(0.f, 1.f, 0.f, 0.f));
		const XMMATRIX Projection = XMMatrixPerspectiveFovLH(XM_PIDIV4, Aspect, 0.1f, CameraDistance + 8.f);
		XMFLOAT4X4 ViewProjection;
		XMStoreFloat4x4(&ViewProjection, View * Projection);
		const float Scale = (std::min)(1.f, 1536.f / (std::max)(Size.x, Size.y));
		const auto Width = (std::max)(1u, static_cast<unsigned>(Size.x * Scale));
		const auto Height = (std::max)(1u, static_cast<unsigned>(Size.y * Scale));

		if (!Renderer)
		{
			Renderer = std::make_unique<FMeshAssetPreviewRenderer>();
		}
		std::string Error;
		if (!Renderer->DrawMaterialSphere(ViewProjection, Shading, Width, Height, PreviewCpuSrv, Error))
		{
			ImGui::GetWindowDrawList()->AddText(Min, IM_COL32(255, 175, 140, 255), Error.c_str());
			return;
		}
		ImGui::GetWindowDrawList()->AddImage(reinterpret_cast<ImTextureID>(PreviewGpuSrv.ptr), Min,
			ImVec2(Min.x + Size.x, Min.y + Size.y));
	}

	void DrawPreview(const FMaterialDocument* Document)
	{
		if (!PreviewCpuSrv.ptr || !PreviewGpuSrv.ptr)
		{
			DrawError("The material preview is unavailable.");
			return;
		}
		const auto& Data = Document && Document->bLoaded ? Document->Data : DefaultMaterial;
		if (ImGui::Button("Reset View"))
		{
			Yaw = DefaultYaw;
			Pitch = DefaultPitch;
			Distance = DefaultDistance;
		}
		const char* OrbitHint = "Drag to orbit, scroll to zoom";
		const auto& Style = ImGui::GetStyle();
		const float ToolbarWidth = ImGui::GetItemRectSize().x + Style.ItemSpacing.x + ImGui::CalcTextSize(OrbitHint).x;
		if (ImGui::GetContentRegionAvail().x >= ToolbarWidth)
		{
			ImGui::SameLine();
			ImGui::TextDisabled("%s", OrbitHint);
		}
		else if (ImGui::IsItemHovered())
		{
			ImGui::SetTooltip("%s", OrbitHint);
		}

		const bool bRetryAvailable = !BaseColorBinding.Error.empty() || !NormalBinding.Error.empty();
		const bool bReload = bRetryAvailable && ImGui::Button("Reload Textures");
		FMaterialPreviewShading Shading;
		Shading.BaseColor = XMFLOAT3(Data.BaseColor[0], Data.BaseColor[1], Data.BaseColor[2]);
		Shading.Metallic = Data.Metallic;
		Shading.Roughness = Data.Roughness;
		Shading.BaseColorSrv = BaseColorBinding.GpuSrv;
		Shading.NormalSrv = NormalBinding.GpuSrv;
		Shading.bHasBaseColorTexture = UpdateTextureBinding(BaseColorBinding, Data.BaseColorTexture, bReload);
		Shading.bHasNormalTexture = UpdateTextureBinding(NormalBinding, Data.NormalTexture, bReload);
		Shading.bBaseColorNeedsSrgbDecode = BaseColorBinding.bNeedsSrgbDecode;
		if (!BaseColorBinding.Error.empty())
		{
			DrawError("Base Color Texture: " + BaseColorBinding.Error);
		}
		if (!NormalBinding.Error.empty())
		{
			DrawError("Normal Texture: " + NormalBinding.Error);
		}
		DrawViewport(Shading);
	}

	void DrawMaterialWorkspace(FMaterialDocument* Document)
	{
		const ImVec2 Available = ImGui::GetContentRegionAvail();
		if (Available.x < 4.f)
		{
			return;
		}
		const ImVec2 Start = ImGui::GetCursorPos();
		const ImVec2 Spacing = ImGui::GetStyle().ItemSpacing;
		const float Scale = ImGui::GetFontSize() / 13.f;
		const bool bStacked = Available.x < 580.f * Scale;
		const float WorkspaceHeight = (std::max)(190.f * Scale, Available.y - Spacing.y);
		const float PreviewHeight = bStacked ? (std::min)(WorkspaceHeight * 0.48f, Available.x) : WorkspaceHeight;
		const float PropertiesWidth = bStacked ? Available.x : (std::min)(Available.x * 0.46f, 440.f * Scale);
		const float PropertiesHeight = bStacked ? WorkspaceHeight - PreviewHeight - Spacing.y : WorkspaceHeight;
		const float PreviewWidth = bStacked ? Available.x : Available.x - PropertiesWidth - Spacing.x;

		// Submit the properties before the sphere so changes reach the preview in the same frame.
		ImGui::SetCursorPos(bStacked ? ImVec2(Start.x, Start.y + PreviewHeight + Spacing.y) :
			ImVec2(Start.x + PreviewWidth + Spacing.x, Start.y));
		if (ImGui::BeginChild("MaterialProperties", ImVec2(PropertiesWidth, PropertiesHeight), true))
		{
			if (Document)
			{
				DrawDocument(*Document);
			}
			else
			{
				ImGui::TextWrapped("Open a material from Browse Editor.");
			}
		}
		ImGui::EndChild();
		const float EndY = ImGui::GetCursorPosY();

		ImGui::SetCursorPos(Start);
		if (ImGui::BeginChild("MaterialViewport", ImVec2(PreviewWidth, PreviewHeight), true,
			ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
		{
			DrawPreview(Document);
		}
		ImGui::EndChild();
		if (bStacked)
		{
			ImGui::SetCursorPosY(EndY);
		}
	}
}

void MaterialEditor::Configure(ID3D12DescriptorHeap* Heap, UINT FirstDescriptor, UINT DescriptorStride)
{
	if (!Heap || !DescriptorStride)
	{
		return;
	}
	const auto CpuStart = Heap->GetCPUDescriptorHandleForHeapStart();
	const auto GpuStart = Heap->GetGPUDescriptorHandleForHeapStart();
	PreviewCpuSrv = CD3DX12_CPU_DESCRIPTOR_HANDLE(CpuStart, FirstDescriptor, DescriptorStride);
	PreviewGpuSrv = CD3DX12_GPU_DESCRIPTOR_HANDLE(GpuStart, FirstDescriptor, DescriptorStride);
	BaseColorBinding.CpuSrv = CD3DX12_CPU_DESCRIPTOR_HANDLE(CpuStart, FirstDescriptor + 1, DescriptorStride);
	BaseColorBinding.GpuSrv = CD3DX12_GPU_DESCRIPTOR_HANDLE(GpuStart, FirstDescriptor + 1, DescriptorStride);
	NormalBinding.CpuSrv = CD3DX12_CPU_DESCRIPTOR_HANDLE(CpuStart, FirstDescriptor + 2, DescriptorStride);
	NormalBinding.GpuSrv = CD3DX12_GPU_DESCRIPTOR_HANDLE(GpuStart, FirstDescriptor + 2, DescriptorStride);
	BindNullTexture(BaseColorBinding.CpuSrv);
	BindNullTexture(NormalBinding.CpuSrv);
}

void MaterialEditor::Open(const std::string& Path)
{
	const auto AssetPath = fs::path(Path).lexically_normal();
	const auto It = FindDocument(AssetPath);
	if (It == Documents.end())
	{
		auto& Document = Documents.emplace_back();
		Document.Path = AssetPath;
		Document.Label = AssetPath.stem().u8string() + "###MaterialDocument" + std::to_string(NextDocumentId++);
		Document.Load();
		RequestedDocument = &Document;
	}
	else
	{
		if (!It->IsDirty())
		{
			It->Load();
		}
		RequestedDocument = &*It;
	}
	ShowEditor();
}

bool MaterialEditor::LoadForAssignment(const fs::path& Path, FMaterialAssetData& Data, std::string& Error)
{
	const auto AssetPath = Path.lexically_normal();
	if (const auto It = FindDocument(AssetPath); It != Documents.end() && It->IsDirty())
	{
		Data = It->Data;
		Error.clear();
		return true;
	}
	return MaterialAsset::Load(AssetPath, Data, Error);
}

void MaterialEditor::ShowEditor()
{
	bEditorOpen = true;
	bFocusEditor = true;
}

void MaterialEditor::Draw(float)
{
	DrawEditorWindow();
}

void MaterialEditor::Shutdown()
{
	Renderer.reset();
	BaseColorBinding = {};
	NormalBinding = {};
	PreviewCpuSrv = {};
	PreviewGpuSrv = {};
	Documents.clear();
	TextureOptions.clear();
	RequestedDocument = nullptr;
	bEditorOpen = false;
	bFocusEditor = false;
}
