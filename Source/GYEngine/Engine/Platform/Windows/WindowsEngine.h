#pragma once

#if defined(_WIN32)
#include "../../Core/Engine.h"
#include "../../Core/Viewport/ViewportInfo.h"
#include "../../Rendering/Enigne/Core/RenderingEngine.h"
#include <filesystem>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#if EDITOR_ENGINE
enum class ELightingBaselineScene;
enum class EPlaceableActorType;
struct FEngineRenderConfig;
class GActorObject;
class CLevel;
#endif
class CDirectXRenderingEngine;
class CWorld;
class CMeshManage;

class CWindowsEngine :public CEngine
{
	friend class IDirectXDeviceInterfece;
public:
	CWindowsEngine();
	~CWindowsEngine();

	virtual int PreInitialize(FWinMainCommandParameters InParameters);

	virtual int Initialize(FWinMainCommandParameters InParameters);
	virtual int PostInitialize();

	virtual void Tick(float DeltaTime);
	virtual void OnResize(int InWidth, int InHeight);

	virtual int PreShutdown();
	virtual int Shutdown();
	virtual int PostShutdown();

	CDirectXRenderingEngine* GetRenderingEngine() const { return RenderingEngine; }
public:
	void InitializeEnginePaths();
public:
	CMeshManage* GetMeshManage() const;
	CWorld* GetWorld()const { return World; }
#if EDITOR_ENGINE
	bool QueueLevelSwitch(const std::filesystem::path& Path, std::string& Error);
	bool QueueActorPlacement(EPlaceableActorType Type, const DirectX::XMFLOAT3& Position);
	bool QueueActorDeletion(GActorObject* Actor, std::string& Error);
	bool QueueActorDeletion(const std::vector<GActorObject*>& Actors, std::string& Error);
	bool QueueActorRename(GActorObject& Actor, std::string Name, std::string& Error);
	bool QueueActorDuplication(const std::vector<GActorObject*>& Actors, std::string& Error);
	bool QueuePrefabPlacement(const std::filesystem::path& Path, const DirectX::XMFLOAT3& Position, std::string& Error);
	bool QueueUndo(bool bRedo, std::string& Error);
	bool CanUndo(bool bRedo) const;
	void BeginEditorChange();
	void FinishEditorChange();
	bool QueueStaticMeshReplacement(GActorObject* Actor, const std::filesystem::path& AssetPath, std::string& Error);
	bool QueueStaticMeshReplacement(GActorObject* Actor, EPlaceableActorType Primitive, std::string& Error);
	bool QueuePlay(std::string& Error);
	bool QueueStop(std::string& Error);
	bool IsPlaying() const { return EditingWorld != nullptr; }
	bool HasPendingPlayTransition() const { return PendingPlayTransition != EPlayTransition::None; }
#endif
public:

	bool CreateMainWindow(FWinMainCommandParameters InParameters);

protected:
#if EDITOR_ENGINE
	enum class EPlayTransition { None, Start, Stop };
	enum class EActorEditOperation { Place, ReplaceMesh, Delete, Rename, Duplicate, Prefab, Undo, Redo };
	struct FActorEditRequest
	{
		EActorEditOperation Operation;
		EPlaceableActorType Type{};
		DirectX::XMFLOAT3 Position{};
		GActorObject* Actor = nullptr;
		std::filesystem::path AssetPath;
		std::vector<GActorObject*> Actors;
		std::string Name;
	};
	struct FEditorSnapshot
	{
		std::unique_ptr<CLevel> Level;
		std::vector<std::uint64_t> Selection;
	};
	FEditorSnapshot CaptureEditorSnapshot(std::string& Error) const;
	void RecordEditorSnapshot(FEditorSnapshot Snapshot);
	bool ReplaceEditingWorld(CLevel Snapshot, const FActorEditRequest& Request,
		size_t ReplacedActorIndex, const std::vector<std::uint64_t>& SelectedIds, std::string& Error);
	bool CanQueueActorEdit() const;
	bool QueueStaticMeshReplacement(GActorObject* Actor, EPlaceableActorType Primitive,
		const std::filesystem::path& AssetPath, std::string& Error);
	bool EditActorInLevel(const FActorEditRequest& Request, std::string& Error);
	bool ConfigureStartupScene(int Count, const LPWSTR* Args);
	bool SwitchLevel(const std::filesystem::path& Path, std::string& Error);
	bool BeginPlay(std::string& Error);
	bool EndPlay(std::string& Error);
	void RemovePlayScriptSnapshot();
	bool ProcessPlayTransition(std::string& Error);
	bool VerifyPlayBaseline(std::string& Error);
	bool VerifyEditorBaseline(std::string& Error);
	ELightingBaselineScene LightingScene{};
	bool bTestScene = false;
	bool bNewLevel = false;
	bool bStandaloneLevel = false;
	std::filesystem::path LevelExportPath;
	std::filesystem::path PendingLevelPath;
	std::optional<FActorEditRequest> PendingActorEdit;
	FEditorSnapshot EditorChangeStart;
	std::vector<FEditorSnapshot> UndoStack;
	std::vector<FEditorSnapshot> RedoStack;
	std::vector<std::filesystem::path> BaselineLevelSwitches;
	size_t NextBaselineLevelSwitch = 0;
	bool bBaselineFrameDrawn = false;
	bool bPlayBaseline = false;
	bool bPlayBaselineVerified = false;
	std::filesystem::path EditorBaselineDirectory;
	bool bEditorBaselineVerified = false;
	bool bDiscardPlayTransitionDelta = false;
	bool bPlayObjectsShutDown = false;
	EPlayTransition PendingPlayTransition = EPlayTransition::None;
	CWorld* EditingWorld = nullptr;
	std::unique_ptr<FEngineRenderConfig> EditingRenderConfig;
#else
	bool ConfigureGameStartup();
#endif
	bool ConfigureLevelCapture(const std::filesystem::path& OutputDirectory);
	bool RestartGameplay(std::string& Error, const std::filesystem::path& Destination = {});
	bool ProcessGameplayRestart();
	void UpdateLevelBaselineViewport();
	void TickSceneObjects(float DeltaTime);
	HWND MainWindowHandle = nullptr;//主windows句柄
	FViewportInfo LightingBaselineViewport{};
	bool bLightingBaseline = false;
	bool bDiscardRestartDelta = false;
	std::filesystem::path StartupLevelPath;
	std::filesystem::path GameplayScriptPath;

protected:
	CDirectXRenderingEngine* RenderingEngine;
#if EDITOR_ENGINE
	class CEditorEngine* EditorEngine = nullptr;
#endif
	CWorld* World = nullptr;
	bool bRenderingReady = false;
};
#endif
