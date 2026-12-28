#include "PlayerController.h"
#include "../Actor/CameraActor.h"
#include "../Actor/Pawn.h"
#include "../Core/Camera.h"
#include "../Core/World.h"

#include <cmath>

void FPlayerController::Initialize()
{
	Unpossess();
	ActiveCamera = nullptr;
	MoveInput = {};
	bDefaultMovementEnabled = true;
	for (auto* Actor : World.GetActors())
	{
		if (!Actor || !Actor->IsLevelActor() || Actor->IsPeriodOfDestruction())
		{
			continue;
		}
		if (auto* Pawn = dynamic_cast<GPawn*>(Actor); Pawn && Pawn->IsAutoPossessed())
		{
			ControlledPawn = Pawn;
		}
		if (auto* Camera = dynamic_cast<GCameraActor*>(Actor); Camera && Camera->IsStartupCamera())
		{
			ActivateCamera(*Camera);
		}
	}
}

bool FPlayerController::Possess(std::string_view PawnName)
{
	auto* Pawn = dynamic_cast<GPawn*>(World.FindUniqueLevelActor(PawnName));
	if (!Pawn)
	{
		return false;
	}
	ControlledPawn = Pawn;
	return true;
}

GPawn* FPlayerController::GetControlledPawn() const
{
	return ControlledPawn && !ControlledPawn->IsPeriodOfDestruction() ? ControlledPawn : nullptr;
}

void FPlayerController::SetMoveInput(float Forward, float Right, float DeltaSeconds)
{
	MoveInput = { Forward, Right };
	if (bDefaultMovementEnabled)
	{
		Move(Forward, Right, DeltaSeconds);
	}
}

bool FPlayerController::Move(float Forward, float Right, float DeltaSeconds)
{
	auto* Pawn = GetControlledPawn();
	return Pawn && Pawn->Move(Forward, Right, DeltaSeconds);
}

bool FPlayerController::SetRotation(float Pitch, float Yaw, float Roll)
{
	auto* Pawn = GetControlledPawn();
	if (!Pawn || !std::isfinite(Pitch) || !std::isfinite(Yaw) || !std::isfinite(Roll))
	{
		return false;
	}
	static_cast<GActorObject&>(*Pawn).SetRotation(
		frotator(std::fmod(Pitch, 360.f), std::fmod(Yaw, 360.f), std::fmod(Roll, 360.f)));
	return true;
}

bool FPlayerController::SetCamera(std::string_view CameraName)
{
	auto* Camera = dynamic_cast<GCameraActor*>(World.FindUniqueLevelActor(CameraName));
	if (!Camera)
	{
		return false;
	}
	ActivateCamera(*Camera);
	return true;
}

bool FPlayerController::IsActiveCamera(const GCameraActor& Camera) const
{
	return ActiveCamera == &Camera && !Camera.IsPeriodOfDestruction();
}

void FPlayerController::ActivateCamera(GCameraActor& Camera)
{
	ActiveCamera = &Camera;
	World.GetCamera()->SetGameplayView(Camera);
}
