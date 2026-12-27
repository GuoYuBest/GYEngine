#include "MeshAssetPreviewData.h"

#include "../../../Engine/Animation/Core/SkinnedAnimationData.h"
#include "../../../Engine/Component/Mesh/Core/MeshAssist.h"
#include "../../../Engine/Component/Mesh/CustomMeshComponent.h"
#include "../../../Engine/Math/EngineMath.h"

#include <algorithm>
#include <cmath>

bool FMeshAssetPreviewData::Load(const std::string& Path, ImportedAsset::EType Type, std::string& Error)
{
	std::vector<uint8_t> Payload;
	if (!ImportedAsset::Read(Path, Type, Payload))
	{
		Error = "Could not read the mesh asset.";
		return false;
	}

	FMeshAssetPreviewData Parsed;
	if (Type == ImportedAsset::EType::Obj)
	{
		FMeshRenderingData Mesh;
		const std::string_view Text(reinterpret_cast<const char*>(Payload.data()), Payload.size());
		if (!CCustomMeshComponent::ReadObjMesh(Text, Mesh))
		{
			Error = "Could not decode the OBJ mesh.";
			return false;
		}
		Parsed.Vertices = std::move(Mesh.Data.VertexData);
		Parsed.Indices = std::move(Mesh.Data.IndexData);
	}
	else if (Type != ImportedAsset::EType::Fbx || !Parsed.LoadFbx(Payload))
	{
		Error = "Could not decode the FBX mesh and its skeleton.";
		return false;
	}

	if (std::any_of(Parsed.Vertices.begin(), Parsed.Vertices.end(), [](const FVertex& Vertex)
		{
			return !std::isfinite(Vertex.Position.x) || !std::isfinite(Vertex.Position.y) || !std::isfinite(Vertex.Position.z);
		}))
	{
		Error = "The mesh contains invalid positions.";
		return false;
	}

	*this = std::move(Parsed);
	Error.clear();
	return true;
}

bool FMeshAssetPreviewData::LoadFbx(const std::vector<uint8_t>& Payload)
{
	FFbxPreviewData Fbx;
	if (!FMeshAssist::ReadFbxPreviewData(Payload, Fbx))
	{
		return false;
	}

	Indices = std::move(Fbx.Mesh.Data.IndexData);
	Vertices.assign(Fbx.Mesh.Data.VertexData.begin(), Fbx.Mesh.Data.VertexData.end());
	if (Fbx.Skeleton.Bones.empty())
	{
		return true;
	}

	BindVertices = std::move(Fbx.Mesh.Data.VertexData);
	BoneParents = std::move(Fbx.Skeleton.BoneInherits);
	BoneEvaluationOrder = std::move(Fbx.BoneEvaluationOrder);
	InverseBindTransforms = std::move(Fbx.InverseBindTransforms);
	for (auto& Bone : Fbx.Skeleton.Bones)
	{
		BindPose.push_back(EngineMath::ToFloat4x4(Bone.BoneMatrix));
		BoneNames.push_back(std::move(Bone.Name));
	}
	BonePositions.resize(BoneNames.size());
	for (auto& Sequence : Fbx.Animation.AnimationSequences)
	{
		ClipNames.push_back(Sequence.first);
		auto& Clip = Clips.emplace_back();
		for (auto& Track : Sequence.second)
		{
			auto& Animation = Clip.Tracks.emplace_back();
			static_cast<FIEBoneAnimation&>(Animation) = std::move(Track);
			Clip.DurationSeconds = (std::max)(Clip.DurationSeconds, Animation.GetTimeLength());
		}
	}
	SetBindPose();
	return true;
}

float FMeshAssetPreviewData::GetDuration(unsigned Clip) const
{
	return Clip < Clips.size() ? Clips[Clip].DurationSeconds : 0.f;
}

void FMeshAssetPreviewData::SetBindPose()
{
	std::copy(BindVertices.begin(), BindVertices.end(), Vertices.begin());
	for (size_t BoneIndex = 0; BoneIndex < BindPose.size(); ++BoneIndex)
	{
		const auto& Transform = BindPose[BoneIndex];
		BonePositions[BoneIndex] = XMFLOAT3(Transform._41, Transform._42, Transform._43);
	}
}

void FMeshAssetPreviewData::SamplePose(unsigned Clip, float TimeSeconds)
{
	if (BindVertices.empty())
	{
		return;
	}
	if (Clip >= Clips.size() || !std::isfinite(TimeSeconds))
	{
		SetBindPose();
		return;
	}

	auto& Animation = Clips[Clip];
	TimeSeconds = std::clamp(TimeSeconds, 0.f, Animation.DurationSeconds);
	std::vector<XMFLOAT4X4> LocalPose(BoneNames.size());
	std::vector<XMFLOAT4X4> GlobalPose(BoneNames.size());
	for (size_t BoneIndex = 0; BoneIndex < LocalPose.size(); ++BoneIndex)
	{
		Animation.Tracks[BoneIndex].ProcessBoneAnimation(TimeSeconds, nullptr, LocalPose[BoneIndex]);
	}
	FSkinnedAnimationData::ProcessBoneTransforms(LocalPose, BoneParents, BoneEvaluationOrder, GlobalPose);

	for (size_t BoneIndex = 0; BoneIndex < GlobalPose.size(); ++BoneIndex)
	{
		auto& Transform = GlobalPose[BoneIndex];
		BonePositions[BoneIndex] = XMFLOAT3(Transform._41, Transform._42, Transform._43);
		XMStoreFloat4x4(&Transform, XMLoadFloat4x4(&InverseBindTransforms[BoneIndex]) * XMLoadFloat4x4(&Transform));
	}
	for (size_t VertexIndex = 0; VertexIndex < BindVertices.size(); ++VertexIndex)
	{
		const auto& BindVertex = BindVertices[VertexIndex];
		const auto& Weights = BindVertex.BoneWeights;
		// Match the mesh shader's packed weights and one-based bone indices.
		const float BoneWeights[] = { Weights.x, Weights.y, Weights.z, 1.f - (Weights.x + Weights.y + Weights.z) };
		XMVECTOR Position = XMVectorZero();
		XMVECTOR Normal = XMVectorZero();
		XMVECTOR Tangent = XMVectorZero();
		for (size_t Slot = 0; Slot < std::size(BoneWeights); ++Slot)
		{
			const unsigned BoneIndex = BindVertex.BoneIndices[Slot];
			if (BoneIndex != 0)
			{
				const auto Transform = XMLoadFloat4x4(&GlobalPose[BoneIndex - 1]);
				Position += XMVector3Transform(XMLoadFloat3(&BindVertex.Position), Transform) * BoneWeights[Slot];
				Normal += XMVector3TransformNormal(XMLoadFloat3(&BindVertex.Normal), Transform) * BoneWeights[Slot];
				Tangent += XMVector3TransformNormal(XMLoadFloat3(&BindVertex.UTangent), Transform) * BoneWeights[Slot];
			}
		}
		auto& Vertex = Vertices[VertexIndex];
		XMStoreFloat3(&Vertex.Position, Position);
		XMStoreFloat3(&Vertex.Normal, XMVector3Normalize(Normal));
		XMStoreFloat3(&Vertex.UTangent, XMVector3Normalize(Tangent));
	}
}
