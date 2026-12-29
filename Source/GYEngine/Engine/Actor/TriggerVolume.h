#pragma once

#include "Core/ActorObject.h"
#include "TriggerVolume.CodeReflection.h"

struct FTriggerEvent;

class GTriggerVolume : public GActorObject
{
	CODEREFLECTION()

public:
	GTriggerVolume();

	bool IsPlayerOverlapping() const { return bPlayerOverlapping; }
	bool HasPlayerEntered() const { return bPlayerEntered; }
	bool HasPlayerExited() const { return bPlayerExited; }

private:
	friend class FPlayerController;
	void UpdatePlayerOverlap(const DirectX::BoundingBox& PlayerEnd, const std::vector<DirectX::XMFLOAT3>& Path,
		std::vector<FTriggerEvent>& Events);
	void ResetPlayerOverlap();

	bool bPlayerOverlapping = false;
	bool bPlayerEntered = false;
	bool bPlayerExited = false;
};
