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
	bCameraFollowInitialized = false;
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
			SetCamera(*Camera);
		}
	}
	UpdateCamera(0.f);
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
		UpdateCamera(0.f);
	}
	return true;
}

void FPlayerController::Unpossess()
{
	AssignPawn(nullptr);
	UpdateCamera(0.f);
}

void FPlayerController::OnActorRemoved(const GActorObject& Actor)
{
	if (ControlledPawn == &Actor)
	{
		Unpossess();
	}
	if (ActiveCamera == &Actor)
	{
		ActiveCamera = nullptr;
		bCameraFollowInitialized = false;
	}
}

void FPlayerController::AssignPawn(GPawn* Pawn)
{
	ControlledPawn = Pawn;
	bJumpRequested = false;
	bRunnerPaused = false;
	ScriptMoveInput.reset();
	PlayerPath.clear();
	ClearTriggers();
	if (Pawn)
	{
		bCameraFollowInitialized = false;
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
	auto* Pawn = GetControlledPawn();
	if (bDefaultMovementEnabled && Pawn && !Pawn->GetRunnerMovement().bEnabled)
	{
		Move(Forward, Right, DeltaSeconds);
	}
}

bool FPlayerController::Move(float Forward, float Right, float DeltaSeconds)
{
	auto* Pawn = GetControlledPawn();
	if (!Pawn)
	{
		return false;
	}
	const auto& Movement = Pawn->GetRunnerMovement();
	if (Movement.bEnabled)
	{
		if (!Movement.bUseMoveInput || bRunnerPaused || !std::isfinite(Forward) || !std::isfinite(Right) ||
			std::abs(Forward) > 1.f || std::abs(Right) > 1.f || !std::isfinite(DeltaSeconds) || DeltaSeconds <= 0.f)
		{
			return false;
		}
		// Apply horizontal intent with the next physics update, so gravity advances only once.
		ScriptMoveInput = FPlayerMoveInput{ Forward, Right };
		return true;
	}
	if (!Pawn->Move(Forward, Right, DeltaSeconds))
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
		UpdateCamera(DeltaSeconds);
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
	const auto Movement = ScriptMoveInput.value_or(bDefaultMovementEnabled ? MoveInput : FPlayerMoveInput{});
	ScriptMoveInput.reset();
	if (!bRunnerPaused)
	{
		Pawn->GetRunnerMovement().Update(World, *Pawn, Movement.Forward, Movement.Right, bJumpRequested, DeltaSeconds, PlayerPath);
	}
	bJumpRequested = false;
	UpdateCamera(DeltaSeconds);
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
	ScriptMoveInput.reset();
	PlayerPath.clear();
	RecordPlayerPosition(*Pawn);
	ClearTriggers();
	bCameraFollowInitialized = false;
	UpdateCamera(0.f);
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
		ScriptMoveInput.reset();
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
	return Camera && SetCamera(*Camera);
}

bool FPlayerController::SetCamera(GCameraActor& Camera)
{
	if (Camera.GetOuter() != &World || !Camera.IsLevelActor() || Camera.IsPeriodOfDestruction())
	{
		return false;
	}
	ActiveCamera = &Camera;
	bCameraFollowInitialized = false;
	World.GetCamera()->SetGameplayView(Camera);
	UpdateCamera(0.f);
	return true;
}

bool FPlayerController::IsActiveCamera(const GCameraActor& Camera) const
{
	return ActiveCamera == &Camera && !Camera.IsPeriodOfDestruction();
}

void FPlayerController::UpdateCamera(float DeltaSeconds)
{
	if (!ActiveCamera || ActiveCamera->IsPeriodOfDestruction())
	{
		return;
	}
	const auto* Pawn = GetControlledPawn();
	if (Pawn && ActiveCamera->GetFollowSettings().bEnabled)
	{
		bCameraFollowInitialized = World.GetCamera()->UpdateGameplayFollow(*ActiveCamera, Pawn->GetPosition(),
			DeltaSeconds, !bCameraFollowInitialized);
	}
	else if (bCameraFollowInitialized)
	{
		World.GetCamera()->SetGameplayView(*ActiveCamera);
		bCameraFollowInitialized = false;
	}
}
