#pragma once

#include "CoreObject/CoreMinimalObject.h"
#include "CodeReflection/CodeReflectionMacroTag.h"
#include "../EngineType.h"
#include "../GameplayFramework/GameplayHud.h"
#include "../GameplayFramework/InputActions.h"
#include "../GameplayFramework/PlayerController.h"
#include "Level.h"
#include "ProjectScript.h"
#include <cstdint>
#include <memory>
#include "World.CodeReflection.h"

struct FInputKey;
class CTransformationComponent;
class CInputComponent;
class GCamera;
class GActorObject;

class CWorld :public CCoreMinimalObject
{
	CODEREFLECTION()
public:
	CWorld();
	~CWorld() override;

	GCamera* GetCamera() const { return Camera; }
	const std::filesystem::path& GetLevelPath() const { return LevelPath; }
	bool SaveLevel(const std::filesystem::path& Path, std::string& Error, bool bReplaceExisting = true);
	bool LoadLevel(const std::filesystem::path& Path, std::string& Error);
	bool HasUnsavedLevelChanges() const;
	void RememberLevelState();
	void InitializeLevelObjects();
	void ShutdownLevelObjects();
	bool SetStartupActor(GActorObject* Actor, bool bEnabled);
	void StartGameplay();
	bool RequestLevelRestart();
	bool ConsumeLevelRestartRequest();
	bool LoadGameplayRestartFrom(const CWorld& Previous, std::string& Error);
	bool RequestGameplayLevel(std::string_view ContentPath);
	std::string ConsumeGameplayLevelRequest();
	bool LoadGameplayDestinationFrom(const CWorld& Previous, const std::filesystem::path& AbsoluteLevelPath,
		std::string& Error);
	bool IsGameplayPaused() const { return bGameplayPaused; }
	void SetGameplayPaused(bool bPaused) { if (bGameplayStarted) { bGameplayPaused = bPaused; } }
	FInputActionMap& GetInputActions() { return InputActions; }
	const FInputActionMap& GetInputActions() const { return InputActions; }
	FGameplayHud& GetGameplayHud() { return GameplayHud; }
	const FGameplayHud& GetGameplayHud() const { return GameplayHud; }
	FPlayerController& GetPlayerController() { return PlayerController; }
	GActorObject* FindUniqueLevelActor(std::string_view Name) const;
	GActorObject* FindLevelActorById(std::uint64_t ActorId) const;
	GActorObject* SpawnRuntimeActor(std::string_view Name);
	bool DestroyRuntimeActor(std::uint64_t ActorId);
	bool StartProjectScript(const std::filesystem::path& ScriptPath, std::string& Error);
	void TickProjectScript(float DeltaSeconds);
#if EDITOR_ENGINE
	bool LoadProjectStarter(std::string& Error);
	bool CapturePlayLevel(CLevel& Snapshot, std::string& Error) const;
	bool LoadPlayLevel(CLevel&& Snapshot, std::string& Error, const std::filesystem::path& SourcePath = {});
	bool LoadEditingSnapshot(CLevel&& Snapshot, const CWorld& Previous, std::string& Error);
	GActorObject* PlaceActor(EPlaceableActorType Type, const DirectX::XMFLOAT3& Position, std::string& Error);
	void SetLevelInputEnabled(bool bEnabled);
#endif

	template<class T>
	T *CreateActorObject(CClassObject* InObjectClass = NULL)
	{
		FCreateObjectParam ParamType;
		ParamType.Class = InObjectClass;
		ParamType.Outer = this;
		T* InArray = CreateObject<T>(ParamType, new T());

		InArray->Rename(InArray->GetName() + "_" + std::to_string(ActorObjects.size()));
		if (InArray->IsLevelActor() && NextActorId < CLevel::FirstRuntimeActorId)
		{
			InArray->ActorId = NextActorId++;
		}
		ActorObjects.push_back(InArray);

		return InArray;
	}
public:
	const vector<GActorObject*> &GetActors() const { return ActorObjects; }
protected:
	CVARIABLE()
	GCamera* Camera;

	//存储我们的Actors
	CVARIABLE()
	vector<GActorObject*> ActorObjects;

private:
	friend class CLevel;
	std::uint64_t NextActorId = 1;
	std::vector<CCoreMinimalObject*> CollectLevelObjects() const;
	bool CaptureLevel(CLevel& Snapshot, std::string& Error) const;
	bool PopulateLevel(CLevel&& Snapshot, const std::filesystem::path& Path, std::string& Error);
#if EDITOR_ENGINE
	std::vector<CInputComponent*> SuspendedInputs;
#endif
	CLevel ActiveLevel;
	FInputActionMap InputActions;
	FGameplayHud GameplayHud;
	FPlayerController PlayerController{ *this };
	std::unique_ptr<FProjectScript> ProjectScript;
	std::filesystem::path LevelPath;
	std::string SavedSceneState;
	std::string GameplayLevelRequest;
	bool bGameplayStarted = false;
	bool bRestartRequested = false;
	bool bGameplayPaused = false;
	bool bLevelObjectsInitialized = false;
};
