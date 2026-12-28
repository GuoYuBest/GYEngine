#include "EditorCommon.h"
#include "../BlueprintEditor/ObjectBlueprintEditor/ObjectBlueprintEditor.h"
#include "../../Engine/Component/Mesh/CustomMeshComponent.h"
#include "../../Engine/Component/Mesh/Core/MeshAssist.h"
#include "../../Engine/Mesh/Core/Mesh.h"
#include "../../Engine/Mesh/Core/Material/Material.h"
#include "../../Engine/Mesh/Core/MeshType.h"
#include "../../Common/OperationHandleSelectManage.h"
#include "Core/MaterialAsset.h"

#include <algorithm>
#include <list>

bool ApplyMaterialAssetToSelection(const FMaterialAssetData& Data,
	const std::filesystem::path& AssetPath, std::string& Error)
{
	auto* Actor = dynamic_cast<GMesh*>(FOperationHandleSelectManage::Get()->GetSelectedActor());
	auto* Mesh = Actor ? Actor->GetMeshComponent() : nullptr;
	if (!Mesh || (Mesh->GetRenderLayerType() != RENDERLAYER_OPAQUE &&
		Mesh->GetRenderLayerType() != RENDERLAYER_SKINNED_OPAQUE))
	{
		Error = "Select an opaque static or skeletal mesh.";
		return false;
	}

	auto* Materials = Mesh->GetMaterials();
	if (Materials->empty() || !Materials->front())
	{
		Error = "The selected mesh has no first material slot.";
		return false;
	}
	std::error_code PathError;
	const auto RelativePath = std::filesystem::relative(AssetPath, FEnginePathHelper::GetEngineContentPath(), PathError);
	if (PathError || RelativePath.empty() || *RelativePath.begin() == L"..")
	{
		Error = "The applied material asset must be inside Content.";
		return false;
	}

	CMaterial& Material = *Materials->front();
	Material.SetMaterialType(EMaterialType::PBR);
	Material.SetBaseColor(fvector_4d(Data.BaseColor[0], Data.BaseColor[1], Data.BaseColor[2], 1.f));
	Material.SetBaseColor(Data.BaseColorTexture);
	Material.SetNormal(Data.NormalTexture);
	Material.SetRoughness(Data.Roughness);
	Material.SetMetallicity(Data.Metallic);
	Material.SetSourceAssetPath(RelativePath.generic_u8string());
	Error.clear();
	return true;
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
