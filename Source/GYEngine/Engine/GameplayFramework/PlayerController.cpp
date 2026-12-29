#include "PlayerController.h"
#include "../Actor/CameraActor.h"
#include "../Actor/Pawn.h"
#include "../Actor/TriggerVolume.h"
#include "../Core/Camera.h"
#include "../Core/World.h"

#include <cmath>

void FPlayerController::Initialize()
{
	Unpossess();
	bJumpWasDown = false;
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
			AssignPawn(Pawn);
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
	if (Pawn != ControlledPawn)
	{
		AssignPawn(Pawn);
	}
	return true;
}

void FPlayerController::Unpossess()
{
	AssignPawn(nullptr);
}

void FPlayerController::AssignPawn(GPawn* Pawn)
{
	ControlledPawn = Pawn;
	bJumpRequested = false;
	bRunnerPaused = false;
	PlayerPath.clear();
	ClearTriggers();
	if (Pawn)
	{
		RunnerStartPosition = Pawn->GetPosition();
		const auto Rotation = Pawn->GetRotationQuat();
		RunnerStartRotation = { Rotation.x, Rotation.y, Rotation.z, Rotation.w };
		Pawn->GetRunnerMovement().Reset();
		RecordPlayerPosition(*Pawn);
	}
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
	if (!Pawn || Pawn->GetRunnerMovement().bEnabled || !Pawn->Move(Forward, Right, DeltaSeconds))
	{
		return false;
	}
	RecordPlayerPosition(*Pawn);
	return true;
}

void FPlayerController::RecordPlayerPosition(const GPawn& Pawn)
{
	const auto Center = Pawn.GetBoxCollision().GetBounds(Pawn).Center;
	if (PlayerPath.empty() || Center.x != PlayerPath.back().x || Center.y != PlayerPath.back().y ||
		Center.z != PlayerPath.back().z)
	{
		PlayerPath.push_back(Center);
	}
}

void FPlayerController::ClearTriggers()
{
	TriggerEvents.clear();
	for (auto* Actor : World.GetActors())
	{
		if (auto* Trigger = dynamic_cast<GTriggerVolume*>(Actor); Trigger && !Trigger->IsPeriodOfDestruction())
		{
			Trigger->ResetPlayerOverlap();
		}
	}
}

void FPlayerController::UpdateRunner(bool bJumpDown, float DeltaSeconds)
{
	TriggerEvents.clear();
	const bool bJumpPressed = bJumpDown && !bJumpWasDown;
	bJumpWasDown = bJumpDown;
	auto* Pawn = GetControlledPawn();
	if (!Pawn)
	{
		if (ControlledPawn)
		{
			Unpossess();
		}
		return;
	}
	if (Pawn->GetRunnerMovement().bEnabled && !bRunnerPaused)
	{
		bJumpRequested |= bJumpPressed;
	}
	if (!std::isfinite(DeltaSeconds) || DeltaSeconds <= 0.f)
	{
		return;
	}
	RecordPlayerPosition(*Pawn);
	if (!bRunnerPaused)
	{
		Pawn->GetRunnerMovement().Update(World, *Pawn, bJumpRequested, DeltaSeconds, PlayerPath);
	}
	bJumpRequested = false;
	const auto Body = Pawn->GetBoxCollision().GetBounds(*Pawn);
	for (auto* Actor : World.GetActors())
	{
		if (auto* Trigger = dynamic_cast<GTriggerVolume*>(Actor); Trigger && !Trigger->IsPeriodOfDestruction())
		{
			Trigger->UpdatePlayerOverlap(Body, PlayerPath, TriggerEvents);
		}
	}
	PlayerPath.clear();
	PlayerPath.push_back(Body.Center);
}

bool FPlayerController::RequestRunnerJump()
{
	const auto* Pawn = GetControlledPawn();
	if (!Pawn || !Pawn->GetRunnerMovement().bEnabled || bRunnerPaused)
	{
		return false;
	}
	bJumpRequested = true;
	return true;
}

bool FPlayerController::ResetRunner()
{
	auto* Pawn = GetControlledPawn();
	if (!Pawn || !Pawn->GetRunnerMovement().bEnabled)
	{
		return false;
	}
	Pawn->SetPosition(RunnerStartPosition);
	Pawn->SetRotationQuat(fquat(RunnerStartRotation.x, RunnerStartRotation.y, RunnerStartRotation.z, RunnerStartRotation.w));
	Pawn->GetRunnerMovement().Reset();
	bJumpRequested = false;
	bRunnerPaused = false;
	PlayerPath.clear();
	RecordPlayerPosition(*Pawn);
	ClearTriggers();
	return true;
}

bool FPlayerController::SetRunnerPaused(bool bPaused)
{
	const auto* Pawn = GetControlledPawn();
	if (!Pawn || !Pawn->GetRunnerMovement().bEnabled)
	{
		return false;
	}
	bRunnerPaused = bPaused;
	if (bPaused)
	{
		bJumpRequested = false;
	}
	return true;
}

bool FPlayerController::HasEnteredTrigger(std::string_view Name) const
{
	const auto* Trigger = dynamic_cast<GTriggerVolume*>(World.FindUniqueLevelActor(Name));
	return Trigger && GetControlledPawn() && Trigger->HasPlayerEntered();
}

bool FPlayerController::HasExitedTrigger(std::string_view Name) const
{
	const auto* Trigger = dynamic_cast<GTriggerVolume*>(World.FindUniqueLevelActor(Name));
	return Trigger && GetControlledPawn() && Trigger->HasPlayerExited();
}

bool FPlayerController::IsOverlappingTrigger(std::string_view Name) const
{
	const auto* Trigger = dynamic_cast<GTriggerVolume*>(World.FindUniqueLevelActor(Name));
	return Trigger && GetControlledPawn() && Trigger->IsPlayerOverlapping();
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
