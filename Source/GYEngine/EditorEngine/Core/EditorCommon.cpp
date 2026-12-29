#include "EditorCommon.h"
#include "../BlueprintEditor/ObjectBlueprintEditor/ObjectBlueprintEditor.h"
#include "../../Engine/Component/Mesh/CustomMeshComponent.h"
#include "../../Engine/Component/Mesh/Core/MeshAssist.h"
#include "../../Engine/Core/World.h"
#include "../../Engine/Mesh/Core/Mesh.h"
#include "../../Engine/Mesh/Core/Material/Material.h"
#include "../../Engine/Mesh/Core/MeshType.h"
#include "../../Engine/Rendering/DirectX12/DDSTextureLoader.h"
#include "../../Common/OperationHandleSelectManage.h"
#include "Core/MaterialAsset.h"

#include <algorithm>
#include <list>

namespace
{
	std::filesystem::path GetMaterialContentPath(const std::filesystem::path& AssetPath)
	{
		std::error_code Error;
		auto RelativePath = std::filesystem::relative(AssetPath, FEnginePathHelper::GetEngineContentPath(), Error);
		if (Error || RelativePath.empty() || RelativePath.has_root_path() || *RelativePath.begin() == L"..")
		{
			return {};
		}
		return RelativePath;
	}

	void SetMaterialAssetParameters(CMaterial& Material, const FMaterialAssetData& Data)
	{
		Material.SetMaterialType(EMaterialType::PBR);
		Material.SetBaseColor(fvector_4d(Data.BaseColor[0], Data.BaseColor[1], Data.BaseColor[2], 1.f));
		Material.SetBaseColor(Data.BaseColorTexture);
		Material.SetNormal(Data.NormalTexture);
		Material.SetRoughness(Data.Roughness);
		Material.SetMetallicity(Data.Metallic);
	}

	bool MatchesMaterialAsset(const std::string& Source, const std::wstring& RelativePath)
	{
		if (Source.empty())
		{
			return false;
		}
		try
		{
			const auto SourcePath = std::filesystem::u8path(Source).generic_wstring();
			return CompareStringOrdinal(SourcePath.c_str(), -1, RelativePath.c_str(), -1, TRUE) == CSTR_EQUAL;
		}
		catch (const std::filesystem::filesystem_error&)
		{
			return false;
		}
	}
}

bool ValidateMaterialTextureKey(const char* Label, const std::string& Key, std::string& Error)
{
	if (Key.empty())
	{
		return true;
	}
	const auto TexturePath = std::filesystem::path(FEnginePathHelper::GetEngineContentPath()) / Key;
	std::vector<uint8_t> Payload;
	bool bIsCube = false;
	if (!ImportedAsset::Read(TexturePath, ImportedAsset::EType::Dds, Payload) ||
		!DirectX::ValidateDDSTextureData(Payload.data(), Payload.size(), bIsCube))
	{
		Error = std::string(Label) + ": the texture asset is missing or unreadable.";
		return false;
	}
	if (bIsCube)
	{
		Error = std::string(Label) + ": choose a 2D texture.";
		return false;
	}
	return true;
}

bool ValidateMaterialTextures(const FMaterialAssetData& Data, std::string& Error)
{
	return ValidateMaterialTextureKey("Base Color Texture", Data.BaseColorTexture, Error) &&
		ValidateMaterialTextureKey("Normal Texture", Data.NormalTexture, Error);
}

bool CanApplyMaterialAssetToMesh(GMesh& Mesh)
{
	const auto* Component = Mesh.GetMeshComponent();
	return Component && (Component->GetRenderLayerType() == RENDERLAYER_OPAQUE ||
		Component->GetRenderLayerType() == RENDERLAYER_SKINNED_OPAQUE);
}

bool ApplyMaterialAssetToMesh(GMesh& Mesh, size_t SlotIndex, const FMaterialAssetData& Data,
	const std::filesystem::path& AssetPath, std::string& Error)
{
	if (!CanApplyMaterialAssetToMesh(Mesh))
	{
		Error = "Select an opaque static or skeletal mesh.";
		return false;
	}

	auto* Materials = Mesh.GetMaterials();
	if (SlotIndex >= Materials->size() || !(*Materials)[SlotIndex])
	{
		Error = "The selected mesh has no material at this slot.";
		return false;
	}
	const auto RelativePath = GetMaterialContentPath(AssetPath);
	if (RelativePath.empty())
	{
		Error = "The applied material asset must be inside Content.";
		return false;
	}
	if (ImportedAsset::GetType(AssetPath) != ImportedAsset::EType::Material)
	{
		Error = "The material asset is missing or unreadable.";
		return false;
	}
	if (!ValidateMaterialTextures(Data, Error))
	{
		return false;
	}

	CMaterial& Material = *(*Materials)[SlotIndex];
	SetMaterialAssetParameters(Material, Data);
	Material.SetSourceAssetPath(RelativePath.generic_u8string());
	Error.clear();
	return true;
}

bool ApplyMaterialAssetToSelection(const FMaterialAssetData& Data,
	const std::filesystem::path& AssetPath, std::string& Error)
{
	auto* Actor = dynamic_cast<GMesh*>(FOperationHandleSelectManage::Get()->GetSelectedActor());
	if (!Actor)
	{
		Error = "Select an opaque static or skeletal mesh.";
		return false;
	}
	return ApplyMaterialAssetToMesh(*Actor, 0, Data, AssetPath, Error);
}

size_t RefreshMaterialAssetInWorld(CWorld& World, const FMaterialAssetData& Data,
	const std::filesystem::path& AssetPath)
{
	const auto RelativePath = GetMaterialContentPath(AssetPath);
	if (RelativePath.empty())
	{
		return 0;
	}

	const auto BindingPath = RelativePath.generic_wstring();
	size_t UpdatedSlots = 0;
	for (auto* Actor : World.GetActors())
	{
		auto* Mesh = dynamic_cast<GMesh*>(Actor);
		if (!Mesh || !CanApplyMaterialAssetToMesh(*Mesh))
		{
			continue;
		}
		for (auto* Material : *Mesh->GetMaterials())
		{
			if (Material && MatchesMaterialAsset(Material->GetSourceAssetPath(), BindingPath))
			{
				SetMaterialAssetParameters(*Material, Data);
				++UpdatedSlots;
			}
		}
	}
	return UpdatedSlots;
}

bool ValidateImportedAsset(ImportedAsset::EType Type, const std::vector<uint8_t>& Payload, std::string& Error)
{
	if (Type == ImportedAsset::EType::Obj)
	{
		FMeshRenderingData Mesh;
		if (!Payload.empty() && CCustomMeshComponent::ReadObjMesh(
			{ reinterpret_cast<const char*>(Payload.data()), Payload.size() }, Mesh))
		{
			return true;
		}
		Error = "Could not read the OBJ. Use a valid triangle mesh within the engine's vertex and file size limits.";
		return false;
	}

	if (Type == ImportedAsset::EType::Dds)
	{
		bool IsCube = false;
		if (DirectX::ValidateDDSTextureData(Payload.data(), Payload.size(), IsCube))
		{
			return true;
		}
		Error = "Could not read the DDS. Use a supported 2D texture or cubemap.";
		return false;
	}

	if (Type == ImportedAsset::EType::Fbx)
	{
		if (FMeshAssist::ValidateFbxPayload(Payload))
		{
			return true;
		}
		Error = "Could not read the FBX as a supported static or animated triangle mesh.";
		return false;
	}

	Error = "This asset format is not supported.";
	return false;
}

namespace
{
	struct FOpenBlueprint
	{
		explicit FOpenBlueprint(const std::string& BlueprintName)
			: Editor(std::make_shared<FObjectBlueprintEditor>())
		{
			Editor->BlueprintName = BlueprintName;
			Editor->InitializeEditor();
		}

		FOpenBlueprint(const FOpenBlueprint&) = delete;
		FOpenBlueprint& operator=(const FOpenBlueprint&) = delete;

		~FOpenBlueprint()
		{
			Editor->ShutdownEditor();
		}

		std::shared_ptr<FObjectBlueprintEditor> Editor;
	};

	std::list<FOpenBlueprint> OpenBlueprints;

	auto FindBlueprint(const std::string& BlueprintName)
	{
		return std::find_if(OpenBlueprints.begin(), OpenBlueprints.end(), [&BlueprintName](const FOpenBlueprint& Item)
		{
			return Item.Editor->BlueprintName == BlueprintName;
		});
	}
}

namespace BlueprintEditorSelected
{
	void Add(EBlueprintSelectedType InType, const std::string& InBlueprintName)
	{
		if (InType != BlueprintSelected_Object || InBlueprintName.empty() ||
			FindBlueprint(InBlueprintName) != OpenBlueprints.end())
		{
			return;
		}

		OpenBlueprints.emplace_back(InBlueprintName);
	}

	void Close(const std::string& InBlueprintName)
	{
		const auto Item = FindBlueprint(InBlueprintName);
		if (Item != OpenBlueprints.end())
		{
			OpenBlueprints.erase(Item);
		}
	}

	void Tick(float DeltaTime)
	{
		for (auto Item = OpenBlueprints.begin(); Item != OpenBlueprints.end();)
		{
			Item->Editor->DrawEditor(DeltaTime);
			if (Item->Editor->bOpenBlueprint)
			{
				++Item;
			}
			else
			{
				// guoyu:就地移除已关闭的窗口，当前迭代器直接移到下一个窗口。
				Item = OpenBlueprints.erase(Item);
			}
		}
	}
}
