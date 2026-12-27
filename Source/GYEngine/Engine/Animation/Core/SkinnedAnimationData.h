#pragma once
#include "../../EngineMinimal.h"
#include "../Skeleton/Skeleton.h"

class CAnimationSequence;
struct FSkinnedTransformation;
struct FSkinnedAnimationData
{
	FSkinnedAnimationData();

	void TickAnimation(float InDeltaTime, FSkinnedTransformation& OutSkinnedTransformation);
	

public:
	float GetTimeLength(const std::string& InSequenceName); 
	float GetCurrentAnimationTimeLength();

public:
	bool ProcessAnimation(const std::string& InSequenceName, float InAnimationTime,CSkeleton* InSkeleton, std::vector<XMFLOAT4X4>& OutUnhandledBoneTransforms);
	void ProcessBoneTransforms(const std::vector<XMFLOAT4X4> &UnhandledBoneTransforms,std::vector<XMFLOAT4X4>& OutBoneTransforms);
	static void ProcessBoneTransforms(const std::vector<XMFLOAT4X4>& InLocalTransforms,
		const std::vector<int>& InHierarchy, const std::vector<size_t>& InEvaluationOrder,
		std::vector<XMFLOAT4X4>& OutBoneTransforms);
	void ProcessBoneTransforms(const std::vector<XMFLOAT4X4>& InBoneTransforms,FSkinnedTransformation& OutSkinnedTransformation);
public:
	std::string CurrentAnimationSequence;

	//骨架
	CSkeleton* Skeleton;

	std::vector<size_t> BoneEvaluationOrder;
	std::vector<XMFLOAT4X4> InverseBindTransforms;

	//动画序列
	std::map<std::string, CAnimationSequence*> Sequences;

	//记录时间
	float AnimationTime;
};
