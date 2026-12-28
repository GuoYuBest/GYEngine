#pragma once

#include <string_view>

class CWorld;
class GCameraActor;
class GPawn;

struct FPlayerMoveInput
{
	float Forward = 0.f;
	float Right = 0.f;
};

class FPlayerController
{
public:
	explicit FPlayerController(CWorld& InWorld) : World(InWorld) {}

	void Initialize();
	bool Possess(std::string_view PawnName);
	void Unpossess() { ControlledPawn = nullptr; }
	GPawn* GetControlledPawn() const;

	FPlayerMoveInput GetMoveInput() const { return MoveInput; }
	void SetMoveInput(float Forward, float Right, float DeltaSeconds);
	void SetDefaultMovementEnabled(bool bEnabled) { bDefaultMovementEnabled = bEnabled; }
	bool Move(float Forward, float Right, float DeltaSeconds);
	bool SetRotation(float Pitch, float Yaw, float Roll);

	bool SetCamera(std::string_view CameraName);
	bool IsActiveCamera(const GCameraActor& Camera) const;

private:
	void ActivateCamera(GCameraActor& Camera);

	CWorld& World;
	// Actors are owned by World and the controller's choices live only in this world.
	GPawn* ControlledPawn = nullptr;
	GCameraActor* ActiveCamera = nullptr;
	FPlayerMoveInput MoveInput;
	bool bDefaultMovementEnabled = true;
};
