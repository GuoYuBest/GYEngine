#pragma once

#include "Core/ActorObject.h"
#include "CameraActor.CodeReflection.h"
#include <algorithm>
#include <cmath>

class GCameraActor : public GActorObject
{
	CODEREFLECTION()

public:
	GCameraActor() = default;

	static constexpr float MinimumFieldOfViewDegrees = 10.f;
	static constexpr float MaximumFieldOfViewDegrees = 120.f;

	bool IsStartupCamera() const { return bStartupCamera; }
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
};
