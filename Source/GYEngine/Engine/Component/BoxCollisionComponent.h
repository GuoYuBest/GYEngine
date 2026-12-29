#pragma once

#include <DirectXMath.h>
#include <DirectXCollision.h>

class GActorObject;

enum class EBoxCollisionMode { Disabled, Block, Overlap };

struct FBoxSweepHit
{
	float Time = 1.f;
	int Axis = 0;
};

class CBoxCollisionComponent
{
public:
	EBoxCollisionMode Mode = EBoxCollisionMode::Disabled;
	DirectX::XMFLOAT3 HalfExtents{ 1.f, 1.f, 1.f };
	DirectX::XMFLOAT3 Offset{};

	DirectX::BoundingBox GetBounds(const GActorObject& Actor) const;
	static bool HasVolume(const DirectX::BoundingBox& Box);
	static bool Sweep(const DirectX::BoundingBox& Moving, const DirectX::XMFLOAT3& Delta,
		const DirectX::BoundingBox& Target, FBoxSweepHit& Hit);
};
