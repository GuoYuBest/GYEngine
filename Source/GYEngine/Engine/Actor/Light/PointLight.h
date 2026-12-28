#pragma once
#include "Core/RangeLight.h"
#include "PointLight.CodeReflection.h"

//G -> Game
class GPointLight :public GRangeLight
{
	CODEREFLECTION()

public:
	GPointLight();

	virtual void Tick(float DeltaTime);
	void SetAnimatePosition(bool bInAnimatePosition);
	bool IsPositionAnimated() const { return bAnimatePosition; }
	float GetAuthoredPositionX(float PositionX) const;
	float time;

private:
	bool bAnimatePosition = true;
	bool bHasAnimatedPosition = false;
	float AuthoredPositionX = 0.f;
	float LastAnimatedPositionX = 0.f;
};
