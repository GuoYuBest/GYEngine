#pragma once

#include <DirectXMath.h>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class CWorld;
class GActorObject;
class GCameraActor;
class GPawn;

struct FPlayerMoveInput
{
	float Forward = 0.f;
	float Right = 0.f;
};

enum class ETriggerEvent { Enter, Exit };

struct FTriggerEvent
{
	std::string Name;
	ETriggerEvent Type;
};

class FPlayerController
{
public:
	explicit FPlayerController(CWorld& InWorld) : World(InWorld) {}

	void Initialize();
	bool Possess(std::string_view PawnName);
	void Unpossess();
	void OnActorRemoved(const GActorObject& Actor);
	GPawn* GetControlledPawn() const;

	FPlayerMoveInput GetMoveInput() const { return MoveInput; }
	void SetMoveInput(float Forward, float Right, float DeltaSeconds);
	void SetDefaultMovementEnabled(bool bEnabled) { bDefaultMovementEnabled = bEnabled; }
	bool Move(float Forward, float Right, float DeltaSeconds);
	bool SetRotation(float Pitch, float Yaw, float Roll);
	void UpdateRunner(bool bJumpDown, float DeltaSeconds);
	bool RequestRunnerJump();
	bool ResetRunner();
	bool SetRunnerPaused(bool bPaused);
	bool HasEnteredTrigger(std::string_view Name) const;
	bool HasExitedTrigger(std::string_view Name) const;
	bool IsOverlappingTrigger(std::string_view Name) const;
	const std::vector<FTriggerEvent>& GetTriggerEvents() const { return TriggerEvents; }

	bool SetCamera(std::string_view CameraName);
	bool SetCamera(GCameraActor& Camera);
	bool IsActiveCamera(const GCameraActor& Camera) const;

private:
	void UpdateCamera(float DeltaSeconds);
	void AssignPawn(GPawn* Pawn);
	void ClearTriggers();
	void RecordPlayerPosition(const GPawn& Pawn);

	CWorld& World;
	// Actors are owned by World and the controller's choices live only in this world.
	GPawn* ControlledPawn = nullptr;
	GCameraActor* ActiveCamera = nullptr;
	FPlayerMoveInput MoveInput;
	std::optional<FPlayerMoveInput> ScriptMoveInput;
	bool bDefaultMovementEnabled = true;
	bool bCameraFollowInitialized = false;
	bool bJumpWasDown = false;
	bool bJumpRequested = false;
	bool bRunnerPaused = false;
	DirectX::XMFLOAT3 RunnerStartPosition{};
	DirectX::XMFLOAT4 RunnerStartRotation{};
	std::vector<DirectX::XMFLOAT3> PlayerPath;
	std::vector<FTriggerEvent> TriggerEvents;
};
