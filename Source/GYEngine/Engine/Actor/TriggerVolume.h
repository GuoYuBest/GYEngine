#pragma once

#include "Core/ActorObject.h"
#include "TriggerVolume.CodeReflection.h"

class GTriggerVolume : public GActorObject
{
	CODEREFLECTION()

public:
	GTriggerVolume();

	bool IsPlayerOverlapping() const { return bPlayerOverlapping; }
	bool HasPlayerEntered() const { return bPlayerEntered; }

private:
	friend class FPlayerController;
	void UpdatePlayerOverlap(const DirectX::BoundingBox& PlayerEnd, const std::vector<DirectX::XMFLOAT3>& Path);
	void ResetPlayerOverlap();

	bool bPlayerOverlapping = false;
	bool bPlayerEntered = false;
};
