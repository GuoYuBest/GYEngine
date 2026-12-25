#include "SkinnedAnimationInstance.h"
#include "../Mesh/Core/SkinnedTransformation.h"
#include <cmath>

CSkinnedAnimationInstance::CSkinnedAnimationInstance()
{

}

void CSkinnedAnimationInstance::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

void CSkinnedAnimationInstance::TickAnimation(float InDeltaTime, FSkinnedTransformation& OutSkinnedTransformation)
{
	const float DurationSeconds = AnimationData.GetCurrentAnimationTimeLength();
	if (DurationSeconds <= 0.f || !std::isfinite(DurationSeconds) || !AnimationData.Skeleton)
	{
		ResetSkinnedTransformation(OutSkinnedTransformation);
		return;
	}

	if (std::isfinite(InDeltaTime) && InDeltaTime > 0.f)
	{
		// guoyu:用秒推进片段，跨过末帧时保留余量，当前帧直接采样下一轮姿态。
		AnimationData.AnimationTime = static_cast<float>(std::fmod(
			static_cast<double>(AnimationData.AnimationTime) + InDeltaTime, static_cast<double>(DurationSeconds)));
	}
	AnimationData.TickAnimation(InDeltaTime, OutSkinnedTransformation);
}

void CSkinnedAnimationInstance::ResetSkinnedTransformation(FSkinnedTransformation& OutSkinnedTransformation)
{
	OutSkinnedTransformation = FSkinnedTransformation();
}
