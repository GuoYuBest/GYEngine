#include "MeshAssist.h"
#include "../../../Mesh/Core/Material/Material.h"
#include "../../../Core/Construction/MacroConstruction.h"
#include "MeshComponent.h"
#include "../SkinnedMeshComponent.h"
#include "../../../Animation/SkinnedAnimationInstance.h"
#include "../../../Math/EngineMath.h"
#include "../../../Animation/Core/AnimationSequence.h"
#include "../../../Mesh/Core/SkinnedTransformation.h"
#include "Core/AssetPackage.h"
#include "Core/ImportedAsset.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <type_traits>

#if THIRD_PARTY_LIBRARY
#include "MeshImportExport.h"

#pragma comment(lib, "GYMeshImportExportTool.lib")

namespace
{
	bool IsPackagedFbx(const std::filesystem::path& Path)
	{
		return _wcsicmp(Path.extension().c_str(), CAssetPackage::FileExtension) == 0;
	}

	template<class T>
	bool BuildFbxGeometry(FIERenderData& RenderData, FRenderContent<T>& OutMesh,
		std::vector<FIEMaterial*>& Materials)
	{
		constexpr size_t MaxVertices = static_cast<size_t>((std::numeric_limits<uint16_t>::max)()) + 1;
		FRenderContent<T> Mesh;
		std::vector<std::vector<uint16_t>> SectionIndices;
		for (auto& Model : RenderData.ModelData)
		{
			std::map<int, size_t> Sections;
			for (const auto& SourceMesh : Model.MeshData)
			{
				const size_t MeshBase = Mesh.Data.VertexData.size();
				if (SourceMesh.VertexData.size() > (MaxVertices - MeshBase) / 3 ||
					SourceMesh.IndexData.size() != SourceMesh.VertexData.size() * 3)
				{
					return false;
				}
				for (size_t TriangleIndex = 0; TriangleIndex < SourceMesh.VertexData.size(); ++TriangleIndex)
				{
					const auto& Triangle = SourceMesh.VertexData[TriangleIndex];
					auto Section = Sections.emplace(Triangle.MaterialID, SectionIndices.size());
					if (Section.second)
					{
						const auto Material = Model.MaterialMap.find(Triangle.MaterialID);
						Materials.push_back(Material == Model.MaterialMap.end() ? nullptr : &Material->second);
						SectionIndices.emplace_back();
					}

					auto& Indices = SectionIndices[Section.first->second];
					for (size_t Corner = 0; Corner < 3; ++Corner)
					{
						const auto& Vertex = Triangle.Vertexs[Corner];
						auto& Dest = Mesh.Data.VertexData.emplace_back();
						Dest.Position = XMFLOAT3(Vertex.Position.x, Vertex.Position.y, Vertex.Position.z);
						Dest.Normal = XMFLOAT3(Vertex.Normal.x, Vertex.Normal.y, Vertex.Normal.z);
						Dest.UTangent = XMFLOAT3(Vertex.Tangent.x, Vertex.Tangent.y, Vertex.Tangent.z);
						Dest.TexCoord = XMFLOAT2(Vertex.UV.x, Vertex.UV.y);
						Dest.Color = XMFLOAT4(Colors::White);
						const auto LocalIndex = SourceMesh.IndexData[TriangleIndex * 3 + Corner];
						if (LocalIndex >= SourceMesh.VertexData.size() * 3)
						{
							return false;
						}
						Indices.push_back(static_cast<uint16_t>(MeshBase + LocalIndex));
					}
				}
			}
		}
		for (const auto& Indices : SectionIndices)
		{
			auto& Section = Mesh.SectionDescribe.emplace_back();
			Section.MatrealIndex = static_cast<int>(Mesh.SectionDescribe.size() - 1);
			Section.IndexSize = Section.VertexSize = static_cast<UINT>(Indices.size());
			Mesh.Data.IndexData.insert(Mesh.Data.IndexData.end(), Indices.begin(), Indices.end());
		}
		if (!Mesh.Data.IsVaild())
		{
			return false;
		}
		OutMesh = std::move(Mesh);
		return true;
	}

	std::string ResolveDiffuseTexture(const std::string& SourceName, const std::filesystem::path& MeshPath)
	{
		namespace fs = std::filesystem;
		if (IsPackagedFbx(MeshPath))
		{
			try
			{
				const fs::path Sibling = MeshPath.parent_path() /
					fs::u8path(SourceName).filename().replace_extension(CAssetPackage::FileExtension);
				const fs::path ContentRoot(FEnginePathHelper::GetEngineContentPath());
				const fs::path Relative = Sibling.lexically_relative(ContentRoot);
				if (!Relative.empty() && *Relative.begin() != L".." &&
					ImportedAsset::GetType(Sibling) == ImportedAsset::EType::Dds)
				{
					return Relative.generic_string();
				}
			}
			catch (const fs::filesystem_error&)
			{
				// Unrepresentable texture paths retain the original reference.
			}
		}
		return SourceName;
	}
}
#endif // THIRD_PARTY_LIBRARY

template<class T>
inline bool FMeshAssist::LoadFBXMeshDataInternal(
	CMeshComponent* InMeshComponent,
	const string& InPath,
	FRenderContent<T>& MeshData, 
	const FIEParam& InParam,
	std::function<bool(const FIERenderData&)> ExtendFunction)
{
	if (!InMeshComponent)
	{
		return false;
	}

#if THIRD_PARTY_LIBRARY
	const std::filesystem::path Path(InPath);
	FIERenderData RenderData;
	if (IsPackagedFbx(Path))
	{
		std::vector<uint8_t> Payload;
		if (!ImportedAsset::Read(Path, ImportedAsset::EType::Fbx, Payload) ||
			!AssetImport::LoadFbxMemory(Payload.data(), Payload.size(), RenderData, InParam))
		{
			return false;
		}
	}
	else
	{
		AssetImport::LoadMeshData(InPath.c_str(), EIEMeshType::IE_FBX, RenderData, InParam);
	}

	std::vector<FIEMaterial*> Materials;
	if (!BuildFbxGeometry(RenderData, MeshData, Materials) || !ExtendFunction(RenderData))
	{
		return false;
	}

	BUILD_OBJECT_PARAMETERS_BY_COMPONENT(, InMeshComponent);
	for (FIEMaterial* Material : Materials)
	{
		auto* Dest = CreateObject<CMaterial>(Param, new CMaterial());
		InMeshComponent->GetMaterials()->push_back(Dest);
		if (!Material)
		{
			continue;
		}

		Dest->Rename(Material->Name);
		auto& Diffuse = Material->DiffuseColor;
		Dest->SetBaseColor(fvector_4d(Diffuse.Buffer()[0], Diffuse.Buffer()[1], Diffuse.Buffer()[2], 1.f));
		auto& Specular = Material->Specular;
		Dest->SetSpecular(fvector_3d(static_cast<float>(Specular.Buffer()[0]),
			static_cast<float>(Specular.Buffer()[1]), static_cast<float>(Specular.Buffer()[2])));
		Dest->SetRefractiveValue(static_cast<float>(Material->Reflectivity.Buffer()[0]));
		if (Material->ShadingModel == "Lambert")
		{
			Dest->SetMaterialType(EMaterialType::Lambert);
		}
		else if (Material->ShadingModel == "Phong")
		{
			Dest->SetMaterialType(EMaterialType::Phong);
		}
		if (!Diffuse.TextureFilename.empty())
		{
			Dest->SetBaseColor(ResolveDiffuseTexture(Diffuse.TextureFilename, Path));
		}
	}

	return true;
#else
	return false;
#endif
}

namespace
{
	bool PrepareSkeleton(const FIESkeleton& Skeleton, std::vector<size_t>& OutOrder,
		std::vector<XMFLOAT4X4>& OutInverseBind)
	{
		const size_t BoneCount = Skeleton.Bones.size();
		constexpr size_t MaxBoneCount = std::extent_v<decltype(FSkinnedTransformation::BoneTransforms)>;
		if (BoneCount == 0 || BoneCount > MaxBoneCount || Skeleton.BoneInherits.size() != BoneCount)
		{
			return false;
		}

		for (size_t Index = 0; Index < BoneCount; ++Index)
		{
			const int Parent = Skeleton.BoneInherits[Index];
			const auto& Bone = Skeleton.Bones[Index];
			if (Parent < -1 || Parent >= static_cast<int>(BoneCount) || !Bone.bBindPose)
			{
				return false;
			}

			const XMFLOAT4X4 Bind = EngineMath::ToFloat4x4(Bone.BoneMatrix);
			XMVECTOR Determinant;
			const XMMATRIX Inverse = XMMatrixInverse(&Determinant, XMLoadFloat4x4(&Bind));
			const float Value = XMVectorGetX(Determinant);
			if (!std::isfinite(Value) || std::abs(Value) <= 1.e-8f ||
				XMMatrixIsNaN(Inverse) || XMMatrixIsInfinite(Inverse))
			{
				return false;
			}

			XMStoreFloat4x4(&OutInverseBind.emplace_back(), Inverse);
		}

		// guoyu:蒙皮索引沿用原骨骼表，另存计算顺序，避免要求父节点在 FBX 权重表中排在子节点前。
		std::vector<bool> Added(BoneCount, false);
		while (OutOrder.size() < BoneCount)
		{
			const size_t Before = OutOrder.size();
			for (size_t Index = 0; Index < BoneCount; ++Index)
			{
				const int Parent = Skeleton.BoneInherits[Index];
				if (!Added[Index] && (Parent < 0 || Added[Parent]))
				{
					Added[Index] = true;
					OutOrder.push_back(Index);
				}
			}
			if (OutOrder.size() == Before)
			{
				return false;
			}
		}
		return true;
	}

	bool InstallWeights(const FIEModel& Model, FSkinnedMeshRenderingData& MeshData)
	{
		using FBoneWeight = std::pair<unsigned int, float>;
		std::map<int, std::vector<FBoneWeight>> ControlPointWeights;
		for (size_t BoneIndex = 0; BoneIndex < Model.Skeleton.Bones.size(); ++BoneIndex)
		{
			for (const FIESkinnedWidget& Widget : Model.Skeleton.Bones[BoneIndex].Widgets)
			{
				if (Widget.LinkIndex < 0 || !std::isfinite(Widget.WeightValue) || Widget.WeightValue < 0.f)
				{
					return false;
				}
				if (Widget.WeightValue > 0.f)
				{
					ControlPointWeights[Widget.LinkIndex].emplace_back(static_cast<unsigned int>(BoneIndex + 1), Widget.WeightValue);
				}
			}
		}

		for (auto& Entry : ControlPointWeights)
		{
			auto& Weights = Entry.second;
			std::stable_sort(Weights.begin(), Weights.end(), [](const FBoneWeight& Left, const FBoneWeight& Right)
			{
				return Left.second > Right.second;
			});
			if (Weights.size() > 4)
			{
				Weights.resize(4);
			}

			double Total = 0.0;
			for (const auto& Weight : Weights)
			{
				Total += Weight.second;
			}
			for (auto& Weight : Weights)
			{
				Weight.second = static_cast<float>(Weight.second / Total);
			}
		}

		const auto& ControlPoints = Model.MeshData.front().FBXDefaultIndexData;
		auto& Vertices = MeshData.Data.VertexData;
		if (ControlPoints.size() != Vertices.size())
		{
			return false;
		}

		// guoyu:控制点可以展开成多个三角形顶点，每个顶点都要复制相同的蒙皮权重。
		for (size_t Index = 0; Index < Vertices.size(); ++Index)
		{
			auto Weights = ControlPointWeights.find(ControlPoints[Index]);
			if (Weights == ControlPointWeights.end())
			{
				return false;
			}

			FSkinnedVertex& Vertex = Vertices[Index];
			float StoredWeights[3] = {};
			for (size_t Slot = 0; Slot < Weights->second.size(); ++Slot)
			{
				Vertex.BoneIndices[Slot] = Weights->second[Slot].first;
				if (Slot < std::size(StoredWeights))
				{
					StoredWeights[Slot] = Weights->second[Slot].second;
				}
			}
			Vertex.BoneWeights = XMFLOAT3(StoredWeights[0], StoredWeights[1], StoredWeights[2]);
		}
		return true;
	}

	bool IsValidClip(const FIEAnimationSequence& Sequence, const FIESkeleton& Skeleton)
	{
		if (Sequence.size() != Skeleton.Bones.size())
		{
			return false;
		}

		for (size_t Index = 0; Index < Sequence.size(); ++Index)
		{
			const FIEBoneAnimation& Track = Sequence[Index];
			if (Track.Name != Skeleton.Bones[Index].Name || Track.KeyAnim.size() < 2)
			{
				return false;
			}
			double PreviousTime = -1.0;
			for (const FIEKey& Key : Track.KeyAnim)
			{
				if (!std::isfinite(Key.KeyTime) || Key.KeyTime < 0.0 || Key.KeyTime <= PreviousTime ||
					!std::isfinite(Key.Translation.x) || !std::isfinite(Key.Translation.y) || !std::isfinite(Key.Translation.z) ||
					!std::isfinite(Key.Scale.x) || !std::isfinite(Key.Scale.y) || !std::isfinite(Key.Scale.z) ||
					!std::isfinite(Key.Rotation.x) || !std::isfinite(Key.Rotation.y) ||
					!std::isfinite(Key.Rotation.z) || !std::isfinite(Key.Rotation.w))
				{
					return false;
				}
				PreviousTime = Key.KeyTime;
			}
		}
		return true;
	}
}

bool FMeshAssist::ValidateFbxPayload(const std::vector<uint8_t>& Payload)
{
#if THIRD_PARTY_LIBRARY
	FIERenderData RenderData;
	FSkinnedMeshRenderingData Mesh;
	std::vector<FIEMaterial*> Materials;
	if (!AssetImport::LoadFbxMemory(Payload.data(), Payload.size(), RenderData, FIEParam()) ||
		!BuildFbxGeometry(RenderData, Mesh, Materials))
	{
		return false;
	}
	if (std::none_of(RenderData.ModelData.begin(), RenderData.ModelData.end(), [](const FIEModel& Model)
		{ return !Model.Skeleton.Bones.empty(); }))
	{
		return true;
	}

	const auto& Model = RenderData.ModelData.front();
	std::vector<size_t> BoneOrder;
	std::vector<XMFLOAT4X4> InverseBind;
	return RenderData.ModelData.size() == 1 && Model.MeshData.size() == 1 &&
		Mesh.SectionDescribe.size() == 1 && Model.MaterialMap.size() <= 1 &&
		PrepareSkeleton(Model.Skeleton, BoneOrder, InverseBind) && InstallWeights(Model, Mesh) &&
		std::any_of(Model.AnimationData.AnimationSequences.begin(), Model.AnimationData.AnimationSequences.end(),
			[&Model](const auto& Sequence) { return IsValidClip(Sequence.second, Model.Skeleton); });
#else
	return false;
#endif
}

bool FMeshAssist::ReadFbxPreviewData(const std::vector<uint8_t>& Payload, FFbxPreviewData& OutData)
{
#if THIRD_PARTY_LIBRARY
	FIERenderData RenderData;
	FFbxPreviewData Parsed;
	std::vector<FIEMaterial*> Materials;
	if (!AssetImport::LoadFbxMemory(Payload.data(), Payload.size(), RenderData, FIEParam()) ||
		!BuildFbxGeometry(RenderData, Parsed.Mesh, Materials))
	{
		return false;
	}
	const bool bSkinned = std::any_of(RenderData.ModelData.begin(), RenderData.ModelData.end(),
		[](const FIEModel& Model) { return !Model.Skeleton.Bones.empty(); });
	if (bSkinned)
	{
		auto& Model = RenderData.ModelData.front();
		if (RenderData.ModelData.size() != 1 || Model.MeshData.size() != 1 ||
			Parsed.Mesh.SectionDescribe.size() != 1 || Model.MaterialMap.size() > 1 ||
			!PrepareSkeleton(Model.Skeleton, Parsed.BoneEvaluationOrder, Parsed.InverseBindTransforms) ||
			!InstallWeights(Model, Parsed.Mesh))
		{
			return false;
		}
		for (auto& Sequence : Model.AnimationData.AnimationSequences)
		{
			if (IsValidClip(Sequence.second, Model.Skeleton))
			{
				Parsed.Animation.AnimationSequences.emplace(Sequence.first, std::move(Sequence.second));
			}
		}
		Parsed.Skeleton = std::move(Model.Skeleton);
	}
	OutData = std::move(Parsed);
	return true;
#else
	return false;
#endif
}

bool FMeshAssist::LoadFBXSkinnedMeshData(CMeshComponent* InMeshComponent, const string& InPath, FSkinnedMeshRenderingData& MeshData, const FIEParam& InParam)
{
	auto* Component = dynamic_cast<CSkinnedMeshComponent*>(InMeshComponent);
	if (!Component || !Component->GetAnimationInstance() || !InParam.bOriginalCoordinate)
	{
		return false;
	}

	CSkinnedAnimationInstance* AnimInstance = Component->GetAnimationInstance();
	FSkinnedAnimationData& Data = *AnimInstance->GetAnimationData();
	if (Data.Skeleton)
	{
		return false;
	}

	const bool bLoaded = LoadFBXMeshDataInternal(InMeshComponent, InPath, MeshData, InParam,
	[&](const FIERenderData& RenderData)
	{
		// guoyu:当前蒙皮入口按一个网格和一个材质区段填充顶点，导入前确认边界。
		if (RenderData.ModelData.size() != 1 || RenderData.ModelData.front().MeshData.size() != 1 ||
			MeshData.SectionDescribe.size() != 1 || RenderData.ModelData.front().MaterialMap.size() > 1)
		{
			return false;
		}

		const FIEModel& Model = RenderData.ModelData.front();
		std::vector<size_t> BoneOrder;
		std::vector<XMFLOAT4X4> InverseBind;
		if (!PrepareSkeleton(Model.Skeleton, BoneOrder, InverseBind) || !InstallWeights(Model, MeshData))
		{
			return false;
		}

		BUILD_OBJECT_PARAMETERS_BY_NO_COMPONENT(, AnimInstance);
		for (const auto& Sequence : Model.AnimationData.AnimationSequences)
		{
			if (!IsValidClip(Sequence.second, Model.Skeleton))
			{
				continue;
			}

			auto* Clip = CreateObject<CAnimationSequence>(Param, new CAnimationSequence());
			for (const FIEBoneAnimation& Track : Sequence.second)
			{
				static_cast<FIEBoneAnimation&>(Clip->SequenceData.emplace_back()) = Track;
			}
			Data.Sequences.emplace(Sequence.first, Clip);
		}
		if (Data.Sequences.empty())
		{
			return false;
		}

		Data.Skeleton = CreateObject<CSkeleton>(Param, new CSkeleton());
		for (const FIEBone& Bone : Model.Skeleton.Bones)
		{
			static_cast<FIEBone&>(Data.Skeleton->Bones.emplace_back()) = Bone;
		}
		Data.Skeleton->BoneHierarchy = Model.Skeleton.BoneInherits;
		Data.BoneEvaluationOrder = std::move(BoneOrder);
		Data.InverseBindTransforms = std::move(InverseBind);
		Data.CurrentAnimationSequence = Data.Sequences.begin()->first;
		Data.AnimationTime = 0.f;
		return true;
	});

	if (bLoaded)
	{
		MeshData.SectionDescribe.front().MatrealIndex = 0;
		if (Component->GetMaterials()->empty())
		{
			Component->SpawnDefaultMaterial();
		}
	}
	return bLoaded;
}

bool FMeshAssist::LoadFBXMeshData(CMeshComponent* InMeshComponent, const string& InPath, FMeshRenderingData& MeshData, const FIEParam& InParam)
{
	return LoadFBXMeshDataInternal(InMeshComponent, InPath, MeshData, InParam,
	[](const FIERenderData&)
	{
		return true;
	});
}
