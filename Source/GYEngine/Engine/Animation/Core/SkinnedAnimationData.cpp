#include "SkinnedAnimationData.h"
#include "AnimationSequence.h"
#include "../../Math/EngineMath.h"
#include "../../Mesh/Core/SkinnedTransformation.h"

FSkinnedAnimationData::FSkinnedAnimationData()
{
	Skeleton = nullptr;
	AnimationTime = 0.f;
}

void FSkinnedAnimationData::TickAnimation(float InDeltaTime, FSkinnedTransformation& OutSkinnedTransformation)
{
	if (!Skeleton || BoneEvaluationOrder.empty())
	{
		return;
	}

	const size_t BoneNumber = Skeleton->Bones.size();
	std::vector<XMFLOAT4X4> UnhandledBoneTransforms(BoneNumber);

	// guoyu:先采样当前片段的骨骼局部姿态，再沿父子层级累积变换。
	if (ProcessAnimation(CurrentAnimationSequence, AnimationTime, Skeleton, UnhandledBoneTransforms))
	{
		std::vector<XMFLOAT4X4> BoneTransforms(BoneNumber);
		ProcessBoneTransforms(UnhandledBoneTransforms,BoneTransforms);

		// guoyu:结合骨骼的绑定变换，得到蒙皮着色器使用的矩阵。
		ProcessBoneTransforms(BoneTransforms, OutSkinnedTransformation);
	}
}

bool FSkinnedAnimationData::ProcessAnimation(
	const std::string& InSequenceName,
	float InAnimationTime,
	CSkeleton* InSkeleton,
	std::vector<XMFLOAT4X4>& OutUnhandledBoneTransforms)
{
	auto Sequence = Sequences.find(InSequenceName);
	if (Sequence != Sequences.end())
	{
		Sequence->second->ProcessAnimation(InAnimationTime, InSkeleton, OutUnhandledBoneTransforms);

		return true;
	}

	return false;
}

void FSkinnedAnimationData::ProcessBoneTransforms(const std::vector<XMFLOAT4X4>& UnhandledBoneTransforms, std::vector<XMFLOAT4X4>& OutBoneTransforms)
{
	ProcessBoneTransforms(UnhandledBoneTransforms, Skeleton->BoneHierarchy, BoneEvaluationOrder, OutBoneTransforms);
}

void FSkinnedAnimationData::ProcessBoneTransforms(const std::vector<XMFLOAT4X4>& InLocalTransforms,
	const std::vector<int>& InHierarchy, const std::vector<size_t>& InEvaluationOrder,
	std::vector<XMFLOAT4X4>& OutBoneTransforms)
{
	// guoyu:按导入时确定的先父后子顺序计算全局姿态，结果仍写回原骨骼索引。
	for (size_t Index : InEvaluationOrder)
	{
		XMMATRIX Transform = XMLoadFloat4x4(&InLocalTransforms[Index]);
		const int Parent = InHierarchy[Index];
		if (Parent >= 0)
		{
			Transform = XMMatrixMultiply(Transform, XMLoadFloat4x4(&OutBoneTransforms[Parent]));
		}
		XMStoreFloat4x4(&OutBoneTransforms[Index], Transform);
	}
}

void FSkinnedAnimationData::ProcessBoneTransforms(const std::vector<XMFLOAT4X4>& InBoneTransforms, FSkinnedTransformation& OutSkinnedTransformation)
{
	for (size_t Index = 0; Index < InverseBindTransforms.size(); ++Index)
	{
		const XMMATRIX InverseBind = XMLoadFloat4x4(&InverseBindTransforms[Index]);
		const XMMATRIX BoneTransform = XMLoadFloat4x4(&InBoneTransforms[Index]);
		XMStoreFloat4x4(&OutSkinnedTransformation.BoneTransforms[Index], XMMatrixMultiply(InverseBind, BoneTransform));
	}
}

float FSkinnedAnimationData::GetTimeLength(const std::string& InSequenceName)
{
	auto Iter = Sequences.find(InSequenceName);
	if (Iter != Sequences.end())
	{
		return Iter->second->GetTimeLength();
	}

	return 0.0f;
}

float FSkinnedAnimationData::GetCurrentAnimationTimeLength()
{
	return GetTimeLength(CurrentAnimationSequence);
}
