#pragma once

#include "Core/ActorObject.h"
#include "CameraActor.CodeReflection.h"
#include <algorithm>
#include <cmath>

struct FGameplayCameraFollowSettings
{
	static constexpr float MaximumSmoothing = 100.f;
	bool bEnabled = false;
	DirectX::XMFLOAT3 Offset{ 0.f, 4.f, -8.f };
	float Smoothing = 8.f;
};

class GCameraActor : public GActorObject
{
	CODEREFLECTION()

public:
	GCameraActor() = default;

	static constexpr float MinimumFieldOfViewDegrees = 10.f;
	static constexpr float MaximumFieldOfViewDegrees = 120.f;

	bool IsStartupCamera() const { return bStartupCamera; }
	FGameplayCameraFollowSettings& GetFollowSettings() { return FollowSettings; }
	const FGameplayCameraFollowSettings& GetFollowSettings() const { return FollowSettings; }
	float GetFieldOfViewDegrees() const { return FieldOfViewDegrees; }
	void SetFieldOfViewDegrees(float Degrees)
	{
		if (std::isfinite(Degrees))
		{
			FieldOfViewDegrees = std::clamp(Degrees, MinimumFieldOfViewDegrees, MaximumFieldOfViewDegrees);
		}
	}

private:
	friend class CWorld;
	bool bStartupCamera = false;
	float FieldOfViewDegrees = 45.f;
	FGameplayCameraFollowSettings FollowSettings;
};
