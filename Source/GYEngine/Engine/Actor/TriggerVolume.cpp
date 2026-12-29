#include "TriggerVolume.h"
#include "../GameplayFramework/PlayerController.h"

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
	const std::vector<DirectX::XMFLOAT3>& Path, std::vector<FTriggerEvent>& Events)
{
	bPlayerEntered = false;
	bPlayerExited = false;
	const auto UpdateOverlap = [&](bool bOverlapping)
	{
		if (bOverlapping != bPlayerOverlapping)
		{
			Events.push_back({ GetName(), bOverlapping ? ETriggerEvent::Enter : ETriggerEvent::Exit });
			bPlayerEntered |= bOverlapping;
			bPlayerExited |= !bOverlapping;
			bPlayerOverlapping = bOverlapping;
		}
	};
	const auto& Collision = GetBoxCollision();
	const auto TriggerBounds = Collision.GetBounds(*this);
	if (Collision.Mode != EBoxCollisionMode::Overlap || !CBoxCollisionComponent::HasVolume(TriggerBounds) ||
		!CBoxCollisionComponent::HasVolume(PlayerEnd))
	{
		UpdateOverlap(false);
		return;
	}

	DirectX::BoundingBox Body = PlayerEnd;
	if (!Path.empty())
	{
		Body.Center = Path.front();
	}
	UpdateOverlap(Overlaps(Body, TriggerBounds));
	for (size_t Index = 1; Index < Path.size(); ++Index)
	{
		const auto& Center = Path[Index];
		if (!bPlayerOverlapping)
		{
			FBoxSweepHit Hit;
			const DirectX::XMFLOAT3 Delta{ Center.x - Body.Center.x, Center.y - Body.Center.y, Center.z - Body.Center.z };
			if (CBoxCollisionComponent::Sweep(Body, Delta, TriggerBounds, Hit) && Hit.Time < 1.f)
			{
				UpdateOverlap(true);
			}
		}
		Body.Center = Center;
		UpdateOverlap(Overlaps(Body, TriggerBounds));
	}
	UpdateOverlap(Overlaps(PlayerEnd, TriggerBounds));
}

void GTriggerVolume::ResetPlayerOverlap()
{
	bPlayerOverlapping = false;
	bPlayerEntered = false;
	bPlayerExited = false;
}
