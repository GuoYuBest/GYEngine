#pragma once
#include "../Engine/Core/Engine.h"
#include "Core/EditorBase.h"

class CWorld;
class GActorObject;
class FLogEditor;
class FToolbarEditor;

struct FEditorWindowVisibility
{
	bool bOutLine = true;
	bool bDetails = true;
	bool bBrowse = true;
	bool bLog = true;
	bool bPlaceActors = true;
	bool bPerformanceDetails = false;
};

class CEditorEngine :public CEngine,public FEditorBase
{
public:
	CEditorEngine();

	virtual int PreInitialize(
#if defined(_WIN32)
		FWinMainCommandParameters InParameters
#endif // 1
	);

	virtual int Initialize(
#if defined(_WIN32)
		FWinMainCommandParameters InParameters
#endif // 1
	) ;
	virtual int PostInitialize();

	virtual void Tick(float DeltaTime) {};
	virtual void OnResize(int InWidth, int InHeight);

	virtual int PreShutdown();
	virtual int Shutdown();
	virtual int PostShutdown();

public:
#if EDITOR_ENGINE
	void InitializeOperationHandles(CWorld& World, bool bBindToEditor = true);
	void BindLevelOperationHandles(CWorld& World);
	void ResetLevelSelection();
	void ReportLevelSwitchError(std::string Error);
	void ConfigureTestSceneWorkspace();
	bool TrySelectViewportLight(int ScreenX, int ScreenY);
	const RECT& GetSceneViewportRect() const { return SceneViewportRect; }
#endif
	virtual void InitializeEditor();
	virtual void DrawEditor(float DeltaTime);
	virtual void ShutdownEditor();

public:
	void DrawWorkspace();

protected:
	FEditorWindowVisibility WindowVisibility;
	bool bTestSceneWorkspace = false;
	std::shared_ptr<FToolbarEditor> ToolbarEditor;
	std::shared_ptr<FLogEditor> LogEditor;
	std::vector<std::shared_ptr<FEditorBase>> Editors;

#if EDITOR_ENGINE
private:
	struct FViewportLightBadge
	{
		GActorObject* Actor;
		ImVec2 Center;
		float HalfSize;
	};

	void DrawViewportLightBadges(const CWorld& World, const ImVec2& ClipMin, const ImVec2& ClipMax);
	const FViewportLightBadge* FindViewportLightBadge(const ImVec2& Point) const;
	const CWorld* ViewportLightBadgeWorld = nullptr;
	std::vector<FViewportLightBadge> ViewportLightBadges;
	RECT SceneViewportRect{};
#endif
};
