#pragma once

#if defined(_WIN32)
#include "../../Core/Engine.h"
#include "../../Core/Viewport/ViewportInfo.h"
#include "../../Rendering/Enigne/Core/RenderingEngine.h"
#include <filesystem>
#include <string>
#include <vector>

enum class ELightingBaselineScene;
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
	bool QueueLevelSwitch(const std::filesystem::path& Path, std::string& Error);
public:

	bool CreateMainWindow(FWinMainCommandParameters InParameters);

protected:
	bool ConfigureStartupScene();
	bool ConfigureGameStartup();
	bool ConfigureLevelCapture(const std::filesystem::path& OutputDirectory);
	bool SwitchLevel(const std::filesystem::path& Path, std::string& Error);
	void UpdateLevelBaselineViewport();
	HWND MainWindowHandle = nullptr;//主windows句柄
	ELightingBaselineScene LightingScene{};
	FViewportInfo LightingBaselineViewport{};
	bool bLightingBaseline = false;
	bool bTestScene = false;
	bool bNewLevel = false;
	bool bStandaloneLevel = false;
	bool bGameRuntime = false;
	std::filesystem::path StartupLevelPath;
	std::filesystem::path LevelExportPath;
	std::filesystem::path PendingLevelPath;
	std::vector<std::filesystem::path> BaselineLevelSwitches;
	size_t NextBaselineLevelSwitch = 0;
	bool bBaselineFrameDrawn = false;

protected:
	CDirectXRenderingEngine* RenderingEngine;
#if EDITOR_ENGINE
	class CEditorEngine* EditorEngine = nullptr;
#endif
	CWorld* World = nullptr;
	bool bRenderingReady = false;
};
#endif
