#pragma once

#include "../../../Engine/Animation/Core/BoneAnimation.h"
#include "../../../Engine/Mesh/Core/MeshType.h"
#include "Core/ImportedAsset.h"

class FMeshAssetPreviewData
{
public:
	bool Load(const std::string& Path, ImportedAsset::EType Type, std::string& Error);
	const std::vector<FVertex>& GetVertices() const { return Vertices; }
	const std::vector<uint16_t>& GetIndices() const { return Indices; }
	const std::vector<std::string>& GetBoneNames() const { return BoneNames; }
	const std::vector<int>& GetBoneParents() const { return BoneParents; }
	const std::vector<XMFLOAT3>& GetBonePositions() const { return BonePositions; }
	const std::vector<std::string>& GetClipNames() const { return ClipNames; }
	float GetDuration(unsigned Clip) const;
	void SamplePose(unsigned Clip, float TimeSeconds);

private:
	struct FClip
	{
		std::vector<FBoneAnimation> Tracks;
		float DurationSeconds = 0.f;
	};

	bool LoadFbx(const std::vector<uint8_t>& Payload);
	void SetBindPose();

	std::vector<FVertex> Vertices;
	std::vector<uint16_t> Indices;
	std::vector<FSkinnedVertex> BindVertices;
	std::vector<XMFLOAT4X4> BindPose;
	std::vector<XMFLOAT4X4> InverseBindTransforms;
	std::vector<size_t> BoneEvaluationOrder;
	std::vector<std::string> BoneNames;
	std::vector<int> BoneParents;
	std::vector<XMFLOAT3> BonePositions;
	std::vector<std::string> ClipNames;
	std::vector<FClip> Clips;
};
