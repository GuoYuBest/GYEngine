#include "MeshAssist.h"
#include "../../../Mesh/Core/Material/Material.h"
#include "../../../Core/Construction/MacroConstruction.h"
#include "MeshComponent.h"
#include "../SkinnedMeshComponent.h"
#include "../../../Animation/SkinnedAnimationInstance.h"
#include "../../../Math/EngineMath.h"
#include "../../../Animation/Core/AnimationSequence.h"
#include "../../../Mesh/Core/SkinnedTransformation.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <type_traits>

#if THIRD_PARTY_LIBRARY
#include "MeshImportExport.h"

#pragma comment(lib, "GYMeshImportExportTool.lib")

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
	FIERenderData RenderData;
	AssetImport::LoadMeshData(InPath.c_str(), EIEMeshType::IE_FBX, RenderData, InParam);
	if (RenderData.ModelData.empty())
	{
		return false;
	}

	for (auto& TmpModel : RenderData.ModelData)
	{
		auto FindSection = [&](int InMatrealIndex)->FMeshSection*
		{
			for (auto& Tmp : MeshData.SectionDescribe)
			{
				if (Tmp.MatrealIndex == InMatrealIndex)
				{
					return &Tmp;
				}
			}

			MeshData.SectionDescribe.push_back(FMeshSection());
			FMeshSection& Section = MeshData.SectionDescribe[MeshData.SectionDescribe.size() - 1];

			Section.MatrealIndex = InMatrealIndex;

			return &Section;
		};

		//模型处理
		for (auto& MeshTmp : TmpModel.MeshData)
		{
			for (auto& VertexTmp : MeshTmp.VertexData)
			{
				//三角形赋值
				for (int i = 0; i < 3; i++)
				{
					MeshData.Data.VertexData.push_back(T());
					T& InVertex = MeshData.Data.VertexData[MeshData.Data.VertexData.size() - 1];

					InVertex.Position.x = VertexTmp.Vertexs[i].Position.x;
					InVertex.Position.y = VertexTmp.Vertexs[i].Position.y;
					InVertex.Position.z = VertexTmp.Vertexs[i].Position.z;

					InVertex.Normal.x = VertexTmp.Vertexs[i].Normal.x;
					InVertex.Normal.y = VertexTmp.Vertexs[i].Normal.y;
					InVertex.Normal.z = VertexTmp.Vertexs[i].Normal.z;

					InVertex.UTangent.x = VertexTmp.Vertexs[i].Tangent.x;
					InVertex.UTangent.y = VertexTmp.Vertexs[i].Tangent.y;
					InVertex.UTangent.z = VertexTmp.Vertexs[i].Tangent.z;

					InVertex.TexCoord.x = VertexTmp.Vertexs[i].UV.x;
					InVertex.TexCoord.y = VertexTmp.Vertexs[i].UV.y;
				}

				//Section
				if (FMeshSection* Section = FindSection(VertexTmp.MaterialID))
				{
					Section->IndexSize += 3;
					Section->VertexSize += 3;
				}
			}

			//拷贝
			MeshData.Data.IndexData.insert(
				MeshData.Data.IndexData.end(),
				MeshTmp.IndexData.begin(),
				MeshTmp.IndexData.end());
		}

	}

	if (!MeshData.Data.IsVaild() || !ExtendFunction(RenderData))
	{
		return false;
	}

	for (auto& TmpModel : RenderData.ModelData)
	{
		//多材质
		BUILD_OBJECT_PARAMETERS_BY_COMPONENT(,InMeshComponent);
		if (vector<CMaterial*>* InMaterials = InMeshComponent->GetMaterials())
		{
			for (auto& MaterialTmp : TmpModel.MaterialMap)
			{
				InMaterials->push_back(CreateObject<CMaterial>(Param, new CMaterial()));
				if (CMaterial* InMaterial = (*InMaterials)[InMaterials->size() - 1])
				{
					InMaterial->Rename(MaterialTmp.second.Name);

					auto& Diffuse = MaterialTmp.second.DiffuseColor;
					InMaterial->SetBaseColor(fvector_4d(Diffuse.Buffer()[0], Diffuse.Buffer()[1], Diffuse.Buffer()[2], 1.f));

					auto& Specular = MaterialTmp.second.Specular;
					InMaterial->SetSpecular(fvector_3d((float)Specular.Buffer()[0], (float)Specular.Buffer()[1], (float)Specular.Buffer()[2]));

					auto& Reflectivity = MaterialTmp.second.Reflectivity;
					InMaterial->SetRefractiveValue(*(float*)Reflectivity.Buffer());

					//shader设置
					if (MaterialTmp.second.ShadingModel == "Lambert")
					{
						InMaterial->SetMaterialType(EMaterialType::Lambert);
					}
					else if (MaterialTmp.second.ShadingModel == "Phong")
					{
						InMaterial->SetMaterialType(EMaterialType::Phong);
					}

					if (!MaterialTmp.second.DiffuseColor.TextureFilename.empty())
					{


						InMaterial->SetBaseColor(MaterialTmp.second.DiffuseColor.TextureFilename);
					}
				}
			}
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
