#include "TriggerVolume.h"

#include <cmath>

namespace
{
	bool Overlaps(const DirectX::BoundingBox& A, const DirectX::BoundingBox& B)
	{
		return std::abs(double(A.Center.x) - B.Center.x) < double(A.Extents.x) + B.Extents.x &&
			std::abs(double(A.Center.y) - B.Center.y) < double(A.Extents.y) + B.Extents.y &&
			std::abs(double(A.Center.z) - B.Center.z) < double(A.Extents.z) + B.Extents.z;
	}
}

GTriggerVolume::GTriggerVolume()
{
	GetBoxCollision().Mode = EBoxCollisionMode::Overlap;
}

void GTriggerVolume::UpdatePlayerOverlap(const DirectX::BoundingBox& PlayerEnd,
	const std::vector<DirectX::XMFLOAT3>& Path)
{
	const auto& Collision = GetBoxCollision();
	const auto TriggerBounds = Collision.GetBounds(*this);
	if (Collision.Mode != EBoxCollisionMode::Overlap || !CBoxCollisionComponent::HasVolume(TriggerBounds) ||
		!CBoxCollisionComponent::HasVolume(PlayerEnd))
	{
		ResetPlayerOverlap();
		return;
	}

	bPlayerEntered = false;
	DirectX::BoundingBox Body = PlayerEnd;
	if (!Path.empty())
	{
		Body.Center = Path.front();
	}
	bool bWasOverlapping = Overlaps(Body, TriggerBounds);
	bPlayerEntered = bWasOverlapping && !bPlayerOverlapping;
	for (size_t Index = 1; Index < Path.size(); ++Index)
	{
		const auto& Center = Path[Index];
		if (!bWasOverlapping)
		{
			FBoxSweepHit Hit;
			const DirectX::XMFLOAT3 Delta{ Center.x - Body.Center.x, Center.y - Body.Center.y, Center.z - Body.Center.z };
			bPlayerEntered |= CBoxCollisionComponent::Sweep(Body, Delta, TriggerBounds, Hit) && Hit.Time < 1.f;
		}
		Body.Center = Center;
		const bool bOverlapping = Overlaps(Body, TriggerBounds);
		bPlayerEntered |= bOverlapping && !bWasOverlapping;
		bWasOverlapping = bOverlapping;
	}
	bPlayerOverlapping = Overlaps(PlayerEnd, TriggerBounds);
	bPlayerEntered |= bPlayerOverlapping && !bWasOverlapping;
}

void GTriggerVolume::ResetPlayerOverlap()
{
	bPlayerOverlapping = false;
	bPlayerEntered = false;
}
