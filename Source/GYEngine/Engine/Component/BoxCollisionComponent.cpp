#include "BoxCollisionComponent.h"
#include "../Actor/Core/ActorObject.h"

#include <algorithm>
#include <cmath>
#include <limits>

DirectX::BoundingBox CBoxCollisionComponent::GetBounds(const GActorObject& Actor) const
{
	const auto& Position = Actor.GetPosition();
	const auto Scale = Actor.GetScale();
	return {
		{ Position.x + Offset.x * Scale.x, Position.y + Offset.y * Scale.y, Position.z + Offset.z * Scale.z },
		{ HalfExtents.x * std::abs(Scale.x), HalfExtents.y * std::abs(Scale.y), HalfExtents.z * std::abs(Scale.z) }
	};
}

bool CBoxCollisionComponent::HasVolume(const DirectX::BoundingBox& Box)
{
	return std::isfinite(Box.Center.x) && std::isfinite(Box.Center.y) && std::isfinite(Box.Center.z) &&
		std::isfinite(Box.Extents.x) && std::isfinite(Box.Extents.y) && std::isfinite(Box.Extents.z) &&
		Box.Extents.x > 0.f && Box.Extents.y > 0.f && Box.Extents.z > 0.f;
}

bool CBoxCollisionComponent::Sweep(const DirectX::BoundingBox& Moving, const DirectX::XMFLOAT3& Delta,
	const DirectX::BoundingBox& Target, FBoxSweepHit& Hit)
{
	if (!HasVolume(Moving) || !HasVolume(Target))
	{
		return false;
	}
	const double Center[] = { Moving.Center.x, Moving.Center.y, Moving.Center.z };
	const double MovingExtents[] = { Moving.Extents.x, Moving.Extents.y, Moving.Extents.z };
	const double TargetCenter[] = { Target.Center.x, Target.Center.y, Target.Center.z };
	const double TargetExtents[] = { Target.Extents.x, Target.Extents.y, Target.Extents.z };
	const double Movement[] = { Delta.x, Delta.y, Delta.z };
	double Entry = -std::numeric_limits<double>::infinity();
	double Exit = std::numeric_limits<double>::infinity();
	int HitAxis = 0;
	for (int Axis = 0; Axis < 3; ++Axis)
	{
		if (!std::isfinite(Movement[Axis]))
		{
			return false;
		}
		const double Extent = MovingExtents[Axis] + TargetExtents[Axis];
		const double RelativeCenter = Center[Axis] - TargetCenter[Axis];
		if (Movement[Axis] == 0.)
		{
			if (std::abs(RelativeCenter) >= Extent)
			{
				return false;
			}
			continue;
		}
		double Near = (-Extent - RelativeCenter) / Movement[Axis];
		double Far = (Extent - RelativeCenter) / Movement[Axis];
		if (Near > Far)
		{
			std::swap(Near, Far);
		}
		if (Near > Entry)
		{
			Entry = Near;
			HitAxis = Axis;
		}
		Exit = (std::min)(Exit, Far);
	}
	// Ignore a grazing contact and an initial overlap. The authored spawn must start outside solid geometry.
	if (Entry < 0. || Entry > 1. || Entry >= Exit)
	{
		return false;
	}
	Hit = { static_cast<float>(Entry), HitAxis };
	return true;
}
