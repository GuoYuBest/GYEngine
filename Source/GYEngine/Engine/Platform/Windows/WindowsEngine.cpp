#include "WindowsEngine.h"
#include "CoreObject/CoreMinimalObject.h"

#include "../../Core/Construction/MacroConstruction.h"
#include "../../Debug/EngineDebug.h"
#include "../../Config/EngineRenderConfig.h"
#include "../../Rendering/Core/Rendering.h"
#include "../../Core/World.h"
#include "../../Core/Camera.h"
#include "../../Math/EngineMath.h"
#include "../../Mesh/Core/MeshManage.h"
#include "../../Rendering/Enigne/DirectX/DirectX12RenderingEngine.h"
#include "../../Component/Input/Input.h"

#if EDITOR_ENGINE
#include "../../../EditorEngine/EditorEngine.h"
#include "../../../Common/OperationHandleSelectManage.h"
#endif

#if defined(_WIN32)
#include "WindowsMessageProcessing.h"

#include <shellapi.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <utility>

#pragma comment(lib, "Shell32.lib")

#if EDITOR_ENGINE
#include "../../Core/DefaultScene.h"
#include "../../Core/GameProject.h"
#include "../../Core/AdvancedLightingScene.h"
#include "../../Core/IndoorBakeRecipe.h"
#include "../../Mesh/Core/Mesh.h"
#endif

namespace
{
	constexpr int LightingBaselineWidth = 1280;
	constexpr int LightingBaselineHeight = 720;

	void UpdateGameplayInput(CWorld& World, const FInputKeyFrame& Keys, float DeltaSeconds)
	{
		auto& Actions = World.GetInputActions();
		Actions.Update(Keys);
		const auto Axis = [&](std::string_view Positive, std::string_view Negative)
		{
			return static_cast<float>(Actions.Get(Positive).bDown) - Actions.Get(Negative).bDown;
		};
		auto& Player = World.GetPlayerController();
		Player.SetMoveInput(Axis("MoveForward", "MoveBackward"), Axis("MoveRight", "MoveLeft"), DeltaSeconds);
		const auto Jump = Actions.Get("Jump");
		if (Jump.bPressed)
		{
			Player.RequestRunnerJump();
		}
		Player.UpdateRunner(Jump.bDown, DeltaSeconds);
	}
#if !EDITOR_ENGINE
	constexpr size_t MaximumStartupPathBytes = 4096;

	bool ReadGameStartupLevel(const std::filesystem::path& Root, std::filesystem::path& Level)
	{
		std::ifstream Manifest(Root / L"GameStartup.txt", std::ios::binary);
		char Bytes[MaximumStartupPathBytes + 1]{};
		Manifest.read(Bytes, sizeof(Bytes));
		if (!Manifest.eof() || Manifest.bad() || Manifest.gcount() == 0)
		{
			return false;
		}

		std::string Text(Bytes, static_cast<size_t>(Manifest.gcount()));
		if (Text.compare(0, 3, "\xEF\xBB\xBF") == 0)
		{
			Text.erase(0, 3);
		}
		if (!Text.empty() && Text.back() == '\n')
		{
			Text.pop_back();
			if (!Text.empty() && Text.back() == '\r')
			{
				Text.pop_back();
			}
		}
		if (Text.empty() || std::any_of(Text.begin(), Text.end(), [](unsigned char Byte)
			{ return Byte < 32 || Byte == 127 || Byte == ':'; }))
		{
			return false;
		}

		std::filesystem::path Relative;
		try
		{
			Relative = std::filesystem::u8path(Text);
		}
		catch (const std::exception&)
		{
			return false;
		}
		if (Relative.empty() || Relative.has_root_path() ||
			_wcsicmp(Relative.begin()->c_str(), L"Content") != 0 ||
			_wcsicmp(Relative.extension().c_str(), CLevel::FileExtension) != 0 ||
			std::any_of(Relative.begin(), Relative.end(), [](const auto& Part)
			{ return Part.empty() || Part == L"." || Part == L".."; }))
		{
			return false;
		}

		std::error_code Error;
		const auto Content = std::filesystem::canonical(Root / L"Content", Error);
		if (Error)
		{
			return false;
		}
		const auto Absolute = std::filesystem::canonical(Root / Relative, Error);
		if (Error || !std::filesystem::is_regular_file(Absolute, Error) || Error)
		{
			return false;
		}
		const auto ContainedPath = Absolute.lexically_relative(Content);
		if (ContainedPath.empty() || *ContainedPath.begin() == L"..")
		{
			return false;
		}
		Level = Absolute;
		return true;
	}

#else
	bool ParseLightingScene(std::wstring_view Preset, ELightingBaselineScene& Scene)
	{
		if (Preset == L"material")
		{
			Scene = ELightingBaselineScene::Material;
			return true;
		}
		if (Preset == L"outdoor")
		{
			Scene = ELightingBaselineScene::Outdoor;
			return true;
		}
		if (Preset == L"indoor")
		{
			Scene = ELightingBaselineScene::Indoor;
			return true;
		}
		if (Preset == L"indoor-alt")
		{
			Scene = ELightingBaselineScene::IndoorAlternate;
			return true;
		}
		if (Preset == L"advanced")
		{
			Scene = ELightingBaselineScene::Advanced;
			return true;
		}
		return false;
	}

	bool IsIndoorScene(ELightingBaselineScene Scene)
	{
		return Scene == ELightingBaselineScene::Indoor || Scene == ELightingBaselineScene::IndoorAlternate;
	}

	bool ApplyLightingOptions(std::wstring_view Options, FEngineRenderConfig& Config)
	{
		while (!Options.empty())
		{
			const auto Separator = Options.find(L',');
			const auto Option = Options.substr(0, Separator);
			if (Option == L"off" || Option == L"ssao" || Option == L"bounce" || Option == L"both")
			{
				if (!Config.bIndoorLightingScene)
				{
					return false;
				}
				Config.bEnableSSAO = Option == L"ssao" || Option == L"both";
				Config.bEnableIndoorBounce = Option == L"bounce" || Option == L"both";
			}
			else if (Option == L"csm") Config.bEnableCascadedShadows = true;
			else if (Option == L"soft") Config.bEnableSoftShadows = true;
			else if (Option == L"point-filter") Config.bEnablePointShadowFiltering = true;
			else if (Option == L"volume") Config.bEnableVolumetricLighting = true;
			else if (Option == L"ssr") Config.bEnableScreenSpaceReflections = true;
			else if (Option == L"ssgi") Config.bEnableScreenSpaceIndirectLighting = true;
			else if (Option == L"probes") Config.bEnableLocalReflectionProbes = true;
			else if (Option == L"no-area") Config.bEnableTestAreaLight = false;
			else if (Option.size() > 4 && Option.substr(0, 4) == L"sky=")
			{
				const auto Key = std::filesystem::path(Option.substr(4)).generic_u8string();
				Config.SkyTextureKey.assign(Key.begin(), Key.end());
			}
			else
			{
				return false;
			}
			if (Separator == std::wstring_view::npos)
			{
				return true;
			}
			Options.remove_prefix(Separator + 1);
			if (Options.empty())
			{
				return false;
			}
		}
		return true;
	}

	const wchar_t* GetTestSceneWindowTitle(ELightingBaselineScene Scene)
	{
		switch (Scene)
		{
		case ELightingBaselineScene::Material: return L"GYEngine - Material Test Scene";
		case ELightingBaselineScene::Outdoor: return L"GYEngine - Outdoor Shadow Test Scene";
		case ELightingBaselineScene::Indoor: return L"GYEngine - Indoor Corner Test Scene";
		case ELightingBaselineScene::IndoorAlternate: return L"GYEngine - Alternate Indoor Test Scene";
		case ELightingBaselineScene::Advanced: return L"GYEngine - Advanced Lighting Test Scene";
		}
		return L"GYEngine - Test Scene";
	}
#endif
}

CWindowsEngine::CWindowsEngine()
	:RenderingEngine(new CDirectX12RenderingEngine())
{
}

CWindowsEngine::~CWindowsEngine()
{
	delete RenderingEngine;
#if EDITOR_ENGINE
	RemovePlayScriptSnapshot();
	delete EditorEngine;
#endif
}

int CWindowsEngine::PreInitialize(FWinMainCommandParameters InParameters)
{
	//自适应屏幕大小绑定
	OnResetSizeDelegate.AddFunction(this, &CWindowsEngine::OnResize);

#if EDITOR_ENGINE
	int Count = 0;
	const std::unique_ptr<LPWSTR, decltype(&LocalFree)> CommandLine(CommandLineToArgvW(GetCommandLineW(), &Count), &LocalFree);
	const LPWSTR* Args = CommandLine.get();
	std::string ProjectError;
	if (!Args)
	{
		ProjectError = "Could not read engine command line.";
	}
	else if (Count > 1 && std::wstring_view(Args[1]) == L"--project")
	{
		if (Count < 3)
		{
			ProjectError = "Usage: --project <file.gyproject> [scene options].";
		}
		else if (FGameProject::Open(Args[2], ProjectError))
		{
			Args += 2;
			Count -= 2;
		}
	}
#endif
	InitializeEnginePaths();

	//日志系统初始化
	std::string LogPath = 
		FEnginePathHelper::ResolveAbsolutePath(
		FEnginePathHelper::GetEngineLogsPath());

	init_log_system(LogPath.c_str());
	Engine_Log("Log Init.");

#if EDITOR_ENGINE
	if (!ProjectError.empty())
	{
		Engine_Log_Error("%s", ProjectError.c_str());
		std::fprintf(stderr, "%s\n", ProjectError.c_str());
		return 1;
	}
	if (const auto* Project = FGameProject::GetActive())
	{
		Engine_Log("Active game project: %s", Project->FilePath.u8string().c_str());
	}
	if (!ConfigureStartupScene(Count, Args))
	{
		return 1;
	}
	EditorEngine = new CEditorEngine();
#else
	if (!ConfigureGameStartup())
	{
		return 1;
	}
#endif
	Engine_Log("Engine pre initialization complete.");

	//渲染引擎初始化
	return RenderingEngine->PreInitialize(InParameters);
}

#if !EDITOR_ENGINE
bool CWindowsEngine::ConfigureGameStartup()
{
	int Count = 0;
	LPWSTR* Args = CommandLineToArgvW(GetCommandLineW(), &Count);
	if (!Args)
	{
		Engine_Log_Error("Could not read game command line.");
		return false;
	}
	std::filesystem::path CaptureDirectory;
	const bool bCaptureGame = Count == 3 && std::wstring_view(Args[1]) == L"--game-baseline" && Args[2][0];
	if (bCaptureGame)
	{
		CaptureDirectory = Args[2];
	}
	LocalFree(Args);
	if (Count != 1 && !bCaptureGame)
	{
		Engine_Log_Error("Usage: GYGame.exe [--game-baseline <new-output-directory>].");
		return false;
	}

	const std::filesystem::path Shaders = FEnginePathHelper::GetEngineShadersPath();
	std::error_code Error;
	if (!std::filesystem::is_directory(Shaders, Error) || Error)
	{
		Engine_Log_Error("The game package is missing its Shaders directory.");
		return false;
	}
	if (!ReadGameStartupLevel(Shaders.parent_path(), StartupLevelPath))
	{
		Engine_Log_Error("GameStartup.txt must name one existing .gylevel under the package Content directory.");
		return false;
	}
	Engine_Log("Game startup level: %s", StartupLevelPath.filename().u8string().c_str());
	return !bCaptureGame || ConfigureLevelCapture(CaptureDirectory);
}
#endif

bool CWindowsEngine::ConfigureLevelCapture(const std::filesystem::path& OutputDirectory)
{
	std::error_code Error;
	if (!std::filesystem::create_directories(OutputDirectory, Error))
	{
		Engine_Log_Error("Baseline capture requires a new writable output directory.");
		return false;
	}
	auto* Config = FEngineRenderConfig::GetRenderConfig();
	Config->ClientWidth = LightingBaselineWidth;
	Config->ClientHeight = LightingBaselineHeight;
	bLightingBaseline = true;
	RenderingEngine->EnableLightingBaseline(OutputDirectory);
	return true;
}

#if EDITOR_ENGINE
bool CWindowsEngine::ConfigureStartupScene(int Count, const LPWSTR* Args)
{
	const std::wstring_view Mode = Count > 1 ? Args[1] : L"";
	const bool bOpenLevel = Mode == L"--open-level";
	bPlayBaseline = Mode == L"--play-baseline";
	const bool bCaptureLevel = Mode == L"--level-baseline" || bPlayBaseline;
	bStandaloneLevel = bOpenLevel;
	bNewLevel = Mode == L"--new-level";
	if (Mode == L"--export-preset-level")
	{
		const bool bGallery = Count == 4 && std::wstring_view(Args[2]) == L"gallery";
		std::error_code Error;
		if (Count == 4 && (bGallery || ParseLightingScene(Args[2], LightingScene)))
		{
			LevelExportPath = std::filesystem::absolute(Args[3], Error);
		}
		if (Error || LevelExportPath.extension() != CLevel::FileExtension ||
			std::filesystem::exists(LevelExportPath, Error) || Error)
		{
			Engine_Log_Error("Usage: --export-preset-level <gallery|material|outdoor|indoor|indoor-alt|advanced> <new-file.gylevel>.");
			return false;
		}
		bTestScene = !bGallery;
		auto* Config = FEngineRenderConfig::GetRenderConfig();
		Config->bIndoorLightingScene = bTestScene && IsIndoorScene(LightingScene);
		Config->bUseAlternateIndoorLayout = bTestScene && LightingScene == ELightingBaselineScene::IndoorAlternate;
		Config->bEnableSSAO = Config->bIndoorLightingScene;
		Config->bEnableIndoorBounce = Config->bIndoorLightingScene;
		Config->bEnableSoftShadows = bTestScene && LightingScene == ELightingBaselineScene::Outdoor;
		Config->bEnableVolumetricLighting = bTestScene && LightingScene == ELightingBaselineScene::Advanced;
		return true;
	}
	if (bNewLevel || bOpenLevel || bCaptureLevel)
	{
		const bool bValidArguments = bCaptureLevel
			? (bPlayBaseline ? Count == 4 : Count >= 4 && Count <= 20) : Count == (bNewLevel ? 2 : 3);
		std::filesystem::path CaptureDirectory;
		std::error_code PathError;
		if (bValidArguments && !bNewLevel)
		{
			StartupLevelPath = std::filesystem::absolute(Args[2], PathError);
			if (bCaptureLevel)
			{
				CaptureDirectory = Args[3];
				for (int Index = 4; Index < Count; ++Index)
				{
					BaselineLevelSwitches.emplace_back(Args[Index]);
				}
			}
		}
		if (!bValidArguments || PathError || (!bNewLevel &&
			_wcsicmp(StartupLevelPath.extension().c_str(), CLevel::FileExtension) != 0))
		{
			Engine_Log_Error("Usage: --new-level, --open-level <file.gylevel>, --level-baseline <file.gylevel> <new-output-directory> [levels-to-switch-through...], or --play-baseline <file.gylevel> <new-output-directory>.");
			return false;
		}
		return !bCaptureLevel || ConfigureLevelCapture(CaptureDirectory);
	}
	const bool bCaptureRequested = Mode == L"--lighting-baseline";
	const bool bTestSceneRequested = Mode == L"--test-scene";
	if (!bCaptureRequested && !bTestSceneRequested)
	{
		if (const auto* Project = FGameProject::GetActive())
		{
			StartupLevelPath = Project->StartupLevel;
			return true;
		}
		const auto GalleryLevel = CLevel::GetContentDirectory() / L"Gallery.gylevel";
		std::error_code Error;
		if (std::filesystem::exists(GalleryLevel, Error))
		{
			StartupLevelPath = GalleryLevel;
		}
		else if (Error)
		{
			Engine_Log_Error("Could not inspect Content/Levels/Gallery.gylevel.");
			return false;
		}
		return true;
	}

	const int RequiredCount = bCaptureRequested ? 4 : 3;
	const auto ExplainUsage = [&]() {
		Engine_Log_Error("Usage: %s", bCaptureRequested
			? "GYEngine.exe --lighting-baseline <scene> <new-output-directory> [lighting-options] [indoor-bake.dds]"
			: "GYEngine.exe --test-scene <scene> [lighting-options] [indoor-bake.dds]");
		return false;
	};
	if (Count < RequiredCount || Count > RequiredCount + 2 ||
		!ParseLightingScene(Args[2], LightingScene) || (bCaptureRequested && !Args[3][0]))
	{
		return ExplainUsage();
	}
	auto* Config = FEngineRenderConfig::GetRenderConfig();
	Config->bIndoorLightingScene = IsIndoorScene(LightingScene);
	Config->bUseAlternateIndoorLayout = LightingScene == ELightingBaselineScene::IndoorAlternate;
	Config->bEnableSSAO = bTestSceneRequested && Config->bIndoorLightingScene;
	Config->bEnableIndoorBounce = Config->bEnableSSAO;
	Config->bEnableSoftShadows = bTestSceneRequested && LightingScene == ELightingBaselineScene::Outdoor;
	Config->bEnableVolumetricLighting = bTestSceneRequested && LightingScene == ELightingBaselineScene::Advanced;
	int ArgumentIndex = RequiredCount;
	if (ArgumentIndex < Count && std::filesystem::path(Args[ArgumentIndex]).extension() != L".dds")
	{
		const std::wstring_view Options = Args[ArgumentIndex++];
		if (Options.empty() || !ApplyLightingOptions(Options, *Config))
		{
			return ExplainUsage();
		}
	}
	if (ArgumentIndex < Count)
	{
		const std::filesystem::path BakePath(Args[ArgumentIndex++]);
		if (!Config->bIndoorLightingScene || BakePath.extension() != L".dds" || ArgumentIndex != Count)
		{
			return ExplainUsage();
		}
		Config->IndoorBouncePath = BakePath;
	}
	if (bTestSceneRequested)
	{
		bTestScene = true;
		return true;
	}

	const std::filesystem::path OutputDirectory(Args[3]);

	return ConfigureLevelCapture(OutputDirectory);
}
#endif

int CWindowsEngine::Initialize(FWinMainCommandParameters InParameters)
{
	if (!CreateMainWindow(InParameters))
	{
		return 1;
	}

	RenderingEngine->SetMainWindowHandle(MainWindowHandle);

	const int Result = RenderingEngine->Initialize(InParameters);
	if (Result != 0)
	{
		return Result;
	}


	//注册对应的world
	BUILD_OBJECT_PARAMETERS_BY_NO_COMPONENT(, this);
	World = CreateObject<CWorld>(Param,new CWorld());
	RenderingEngine->World = World;

	Engine_Log("Engine initialization complete.");

	return 0;
}

int CWindowsEngine::PostInitialize()
{
	// guoyu:场景和操纵器创建时可能录入资源上传命令，先打开初始化命令列表。
	if (!RenderingEngine->BeginSceneUpload())
	{
		return 1;
	}

	if (!StartupLevelPath.empty())
	{
		std::string Error;
		if (!World->LoadLevel(StartupLevelPath, Error))
		{
			Engine_Log_Error("Could not open Level: %s", Error.c_str());
			if (!bLightingBaseline)
			{
				MessageBoxA(MainWindowHandle, Error.c_str(), "Could not open Level", MB_OK | MB_ICONERROR);
			}
			return 1;
		}
#if !EDITOR_ENGINE
		const auto PackageRoot = std::filesystem::path(FEnginePathHelper::GetEngineShadersPath()).parent_path();
		if (!World->GetInputActions().Load(PackageRoot / FInputActionMap::FileName, Error))
		{
			Engine_Log_Error("Could not load game input actions: %s", Error.c_str());
			return 1;
		}
		World->StartGameplay();
		const auto Script = PackageRoot / L"Scripts/Game.js";
		std::error_code ScriptError;
		const bool bHasScript = std::filesystem::exists(Script, ScriptError);
		if (ScriptError || (bHasScript && !World->StartProjectScript(Script, Error)))
		{
			Engine_Log_Error("Could not start game scripts: %s", ScriptError ? ScriptError.message().c_str() : Error.c_str());
			return 1;
		}
		if (bHasScript)
		{
			GameplayScriptPath = Script;
		}
#endif
		if (bLightingBaseline)
		{
			UpdateLevelBaselineViewport();
		}
	}

#if EDITOR_ENGINE
	const bool bNewProjectLevel = bNewLevel && FGameProject::GetActive();
	if (EditorEngine && !bLightingBaseline && LevelExportPath.empty() && !bNewProjectLevel)
	{
		EditorEngine->InitializeOperationHandles(*World);
	}
	if (StartupLevelPath.empty() && (bLightingBaseline || bTestScene))
	{
		XMFLOAT3 Eye{}, Target{};
		const auto* Config = FEngineRenderConfig::GetRenderConfig();
		if (LightingScene == ELightingBaselineScene::Advanced)
		{
			PopulateAdvancedLightingScene(*World, Eye, Target, Config->bEnableTestAreaLight);
		}
		else if (Config->bIndoorLightingScene && !Config->IndoorBouncePath.empty())
		{
			std::string Error;
			FIndoorBakeBounds Bounds;
			if (!FIndoorBakeRecipe::PopulateBundleScene(*World, Config->IndoorBouncePath, Bounds, Error))
			{
				Engine_Log_Error("Could not load indoor bake scene: %s", Error.c_str());
				return 1;
			}
			Target = XMFLOAT3((Bounds.Min.x + Bounds.Max.x) * .5f,
				(Bounds.Min.y + Bounds.Max.y) * .5f, (Bounds.Min.z + Bounds.Max.z) * .5f);
			const float Depth = (std::max)(Bounds.Max.z - Bounds.Min.z, 4.f);
			Eye = XMFLOAT3(Target.x + Depth * .65f, Target.y + Depth * .18f, Bounds.Min.z - Depth * .8f);
		}
		else
		{
			PopulateLightingBaselineScene(*World, LightingScene, Eye, Target);
		}
		auto* Camera = World->GetCamera();
		Camera->SetPosition(Eye);
		if (bLightingBaseline)
		{
			LightingBaselineViewport.ViewPosition = XMFLOAT4(Eye.x, Eye.y, Eye.z, 1.f);
			XMStoreFloat4x4(&LightingBaselineViewport.ViewMatrix,
				XMMatrixLookAtLH(XMLoadFloat3(&Eye), XMLoadFloat3(&Target), XMVectorSet(0.f, 1.f, 0.f, 0.f)));
			XMStoreFloat4x4(&LightingBaselineViewport.ProjectMatrix,
				XMMatrixPerspectiveFovLH(XM_PIDIV4, static_cast<float>(LightingBaselineWidth) / LightingBaselineHeight, 1.f, 10000.f));
		}
		else
		{
			Camera->FaceTarget(EngineMath::ToVector3d(Eye), EngineMath::ToVector3d(Target));
			Camera->BuildViewMatrix(0.f);
		}
	}
	else if (bNewLevel)
	{
		if (bNewProjectLevel)
		{
			std::string Error;
			if (!World->LoadProjectStarter(Error))
			{
				Engine_Log_Error("Could not create a project Level: %s", Error.c_str());
				return 1;
			}
			EditorEngine->InitializeOperationHandles(*World);
		}
		else
		{
			PopulateNewLevelScene(*World);
		}
	}
	else if (StartupLevelPath.empty())
	{
		PopulateDefaultScene(*World);
	}
#endif

	const int Result = RenderingEngine->PostInitialize();
	if (Result != 0)
	{
		return Result;
	}

#if EDITOR_ENGINE
	if (EditorEngine && (bLightingBaseline || bTestScene || bNewLevel || bStandaloneLevel || !LevelExportPath.empty()))
	{
		// Test windows use a session-only layout so they do not overwrite the main editor's layout.
		ImGui::GetIO().IniFilename = nullptr;
	}
	if (EditorEngine && bTestScene)
	{
		EditorEngine->ConfigureTestSceneWorkspace();
	}
#endif
	const auto ActorCount = static_cast<unsigned int>(World->GetActors().size());
#if EDITOR_ENGINE
	if (bLightingBaseline)
	{
		Engine_Log("Lighting baseline scene ready: %u actors.", ActorCount);
	}
	else if (bTestScene || bNewLevel || !StartupLevelPath.empty())
	{
		Engine_Log("Editor scene ready: %u actors (including environment and editor helpers).", ActorCount);
	}
	else
	{
		Engine_Log("Default scene ready: %u actors (including environment and editor helpers).", ActorCount);
	}
#else
	Engine_Log("Game scene ready: %u actors.", ActorCount);
#endif

	for (auto& Tmp : GObjects)
	{
		Tmp->OnInitialize();
	}
#if EDITOR_ENGINE
	World->RememberLevelState();
	if (!BaselineLevelSwitches.empty())
	{
		Engine_Log("Level switch baseline started in window %p with %zu live objects.", MainWindowHandle, GObjects.size());
	}
#endif

	bRenderingReady = true;
#if EDITOR_ENGINE
	if (!LevelExportPath.empty())
	{
		std::string Error;
		if (!World->SaveLevel(LevelExportPath, Error, false))
		{
			Engine_Log_Error("Could not export preset Level: %s", Error.c_str());
			PostQuitMessage(1);
			return 0;
		}
		PostQuitMessage(0);
	}
#endif
	Engine_Log("Engine post initialization complete.");
	return 0;
}

#if EDITOR_ENGINE
bool CWindowsEngine::QueueLevelSwitch(const std::filesystem::path& Path, std::string& Error)
{
	if (IsPlaying() || HasPendingPlayTransition())
	{
		Error = "Stop Play before opening another Level.";
		return false;
	}
	if (!PendingLevelPath.empty() || PendingActorEdit)
	{
		Error = "Another scene operation is already pending.";
		return false;
	}
	std::error_code PathError;
	const auto Absolute = std::filesystem::absolute(Path, PathError);
	if (PathError || _wcsicmp(Absolute.extension().c_str(), CLevel::FileExtension) != 0 ||
		!std::filesystem::is_regular_file(Absolute, PathError))
	{
		Error = "Could not find a valid .gylevel file: " + Path.filename().u8string();
		return false;
	}
	PendingLevelPath = Absolute;
	return true;
}

bool CWindowsEngine::QueuePlay(std::string& Error)
{
	if (!bRenderingReady || !World || (bLightingBaseline && !bPlayBaseline) || !LevelExportPath.empty())
	{
		Error = "The editor scene is not ready to Play.";
		return false;
	}
	if (IsPlaying() || HasPendingPlayTransition() || !PendingLevelPath.empty() || PendingActorEdit)
	{
		Error = "Finish the current scene operation before starting Play.";
		return false;
	}
	PendingPlayTransition = EPlayTransition::Start;
	return true;
}

bool CWindowsEngine::QueueStop(std::string& Error)
{
	if (!IsPlaying() || HasPendingPlayTransition())
	{
		Error = "There is no active Play session ready to stop.";
		return false;
	}
	PendingPlayTransition = EPlayTransition::Stop;
	return true;
}

bool CWindowsEngine::CanQueueActorEdit() const
{
	return bRenderingReady && World && EditorEngine && (!bLightingBaseline || bPlayBaseline) && !IsPlaying() &&
		!HasPendingPlayTransition() && PendingLevelPath.empty() && !PendingActorEdit;
}

bool CWindowsEngine::QueueActorPlacement(EPlaceableActorType Type, const DirectX::XMFLOAT3& Position)
{
	constexpr float MaxPlacementCoordinate = 1.e7f;
	const auto IsValidCoordinate = [](float Coordinate) { return std::abs(Coordinate) <= MaxPlacementCoordinate; };
	if (!CanQueueActorEdit() || !IsValidCoordinate(Position.x) || !IsValidCoordinate(Position.y) ||
		!IsValidCoordinate(Position.z))
	{
		return false;
	}
	PendingActorEdit = FActorEditRequest{EActorEditOperation::Place, Type, Position};
	return true;
}

bool CWindowsEngine::QueueActorDeletion(GActorObject* Actor, std::string& Error)
{
	if (!CanQueueActorEdit())
	{
		Error = "Finish the current scene operation before deleting an actor.";
		return false;
	}
	const auto& Actors = World->GetActors();
	if (!Actor || std::find(Actors.begin(), Actors.end(), Actor) == Actors.end() || !Actor->IsLevelActor() ||
		Actor->IsPeriodOfDestruction())
	{
		return false;
	}
	FActorEditRequest Request{EActorEditOperation::Delete};
	Request.Actor = Actor;
	PendingActorEdit = std::move(Request);
	return true;
}

bool CWindowsEngine::QueueStaticMeshReplacement(GActorObject* Actor, const std::filesystem::path& AssetPath,
	std::string& Error)
{
	return QueueStaticMeshReplacement(Actor, EPlaceableActorType::Actor, AssetPath, Error);
}

bool CWindowsEngine::QueueStaticMeshReplacement(GActorObject* Actor, EPlaceableActorType Primitive, std::string& Error)
{
	return QueueStaticMeshReplacement(Actor, Primitive, {}, Error);
}

bool CWindowsEngine::QueueStaticMeshReplacement(GActorObject* Actor, EPlaceableActorType Primitive,
	const std::filesystem::path& AssetPath, std::string& Error)
{
	if (!CanQueueActorEdit())
	{
		Error = "Finish the current scene operation before changing the mesh.";
		return false;
	}
	const auto& Actors = World->GetActors();
	if (!Actor || std::find(Actors.begin(), Actors.end(), Actor) == Actors.end() || !Actor->IsLevelActor() ||
		Actor->IsPeriodOfDestruction() || !CLevel::CanReplaceStaticMesh(*Actor) ||
		(AssetPath.empty() && !CLevel::GetStaticMeshPrimitiveLabel(Primitive)))
	{
		Error = "Choose a static mesh actor and a built-in or Content mesh.";
		return false;
	}
	FActorEditRequest Request{EActorEditOperation::ReplaceMesh, Primitive};
	Request.Actor = Actor;
	Request.AssetPath = AssetPath;
	PendingActorEdit = std::move(Request);
	return true;
}

bool CWindowsEngine::EditActorInLevel(const FActorEditRequest& Request, std::string& Error)
{
	CWorld* PreviousWorld = World;
	CLevel Snapshot;
	if (!PreviousWorld->CapturePlayLevel(Snapshot, Error))
	{
		return false;
	}
	size_t ReplacedActorIndex = 0;
	if (Request.Operation == EActorEditOperation::ReplaceMesh)
	{
		const bool bReplaced = Request.AssetPath.empty()
			? Snapshot.ReplaceStaticMesh(*PreviousWorld, *Request.Actor, Request.Type, ReplacedActorIndex, Error)
			: Snapshot.ReplaceStaticMesh(*PreviousWorld, *Request.Actor, Request.AssetPath, ReplacedActorIndex, Error);
		if (!bReplaced)
		{
			return false;
		}
	}
	const bool bDeleting = Request.Operation == EActorEditOperation::Delete;
	if (bDeleting && !Snapshot.RemoveActor(*PreviousWorld, *Request.Actor, Error))
	{
		return false;
	}
	const std::string DeletedActorName = bDeleting ? Request.Actor->GetName() : std::string{};
	auto& Config = *FEngineRenderConfig::GetRenderConfig();
	auto PreviousConfig = Config;
	std::unique_ptr<CWorld> Candidate;
	GActorObject* EditedActor = nullptr;
	const auto RestorePreviousScene = [&]()
	{
		World = PreviousWorld;
		RenderingEngine->World = PreviousWorld;
		Config = std::move(PreviousConfig);
		RenderingEngine->CancelSceneReplacement();
	};
	try
	{
		EngineDebug::FScopedRenderErrorRecovery RecoverRenderErrors;
		if (!RenderingEngine->BeginSceneReplacement())
		{
			Error = "Could not prepare the Level for editing.";
			return false;
		}
		BUILD_OBJECT_PARAMETERS_BY_NO_COMPONENT(, this);
		Candidate.reset(CreateObject<CWorld>(Param, new CWorld()));
		World = Candidate.get();
		RenderingEngine->World = World;
		if (!World->LoadEditingSnapshot(std::move(Snapshot), *PreviousWorld, Error))
		{
			RestorePreviousScene();
			return false;
		}
		if (Request.Operation == EActorEditOperation::ReplaceMesh)
		{
			EditedActor = World->GetActors().at(ReplacedActorIndex);
		}
		else if (Request.Operation == EActorEditOperation::Place)
		{
			EditedActor = World->PlaceActor(Request.Type, Request.Position, Error);
			if (!EditedActor)
			{
				RestorePreviousScene();
				return false;
			}
		}
		World->GetCamera()->OnResize(Config.ClientWidth, Config.ClientHeight);
		EditorEngine->InitializeOperationHandles(*World, false);
		World->InitializeLevelObjects();
		if (!RenderingEngine->CommitSceneReplacement())
		{
			Error = "Could not finish updating the Level's render resources.";
			RestorePreviousScene();
			return false;
		}
	}
	catch (const std::exception& Exception)
	{
		RestorePreviousScene();
		Error = "Could not update the Level: " + std::string(Exception.what());
		return false;
	}
	Candidate.release();
	ResetViewportInputForLevelSwitch(MainWindowHandle);
	EditorEngine->ResetLevelSelection();
	EditorEngine->BindLevelOperationHandles(*World);
	delete PreviousWorld;
	if (EditedActor)
	{
		FOperationHandleSelectManage::Get()->SetSelectedActor(EditedActor);
		Engine_Log("%s actor in the current Level: %s", Request.Operation == EActorEditOperation::ReplaceMesh ? "Updated" : "Placed",
			EditedActor->GetName().c_str());
	}
	else
	{
		Engine_Log("Deleted actor from the current Level: %s", DeletedActorName.c_str());
	}
	return true;
}

bool CWindowsEngine::BeginPlay(std::string& Error)
{
	CWorld* PreviousWorld = World;
	auto& Config = *FEngineRenderConfig::GetRenderConfig();
	std::unique_ptr<FEngineRenderConfig> PreviousConfig;
	std::unique_ptr<CWorld> Candidate;
	bool bInputSuspended = false;
	struct FPlayScriptFile
	{
		std::filesystem::path Path;
		~FPlayScriptFile()
		{
			if (!Path.empty())
			{
				std::error_code Ignored;
				std::filesystem::remove(Path, Ignored);
			}
		}
	} CompiledScript;
	const auto RestoreEditor = [&]()
	{
		World = PreviousWorld;
		RenderingEngine->World = PreviousWorld;
		EditingWorld = nullptr;
		if (PreviousConfig)
		{
			Config = std::move(*PreviousConfig);
			PreviousConfig.reset();
		}
		RenderingEngine->CancelSceneReplacement();
		if (bInputSuspended)
		{
			bInputSuspended = false;
			PreviousWorld->SetLevelInputEnabled(true);
		}
	};
	try
	{
		EngineDebug::FScopedRenderErrorRecovery RecoverRenderErrors;
		if (!FGameProject::CompileTypeScript(CompiledScript.Path, Error, true))
		{
			return false;
		}
		CLevel Snapshot;
		if (!PreviousWorld->CapturePlayLevel(Snapshot, Error))
		{
			return false;
		}
		PreviousConfig = std::make_unique<FEngineRenderConfig>(Config);
		if (!RenderingEngine->BeginSceneReplacement())
		{
			Error = "Could not prepare render resources for Play.";
			return false;
		}
		ResetViewportInputForLevelSwitch(MainWindowHandle);
		bInputSuspended = true;
		PreviousWorld->SetLevelInputEnabled(false);
		EditingWorld = PreviousWorld;
		BUILD_OBJECT_PARAMETERS_BY_NO_COMPONENT(, this);
		Candidate.reset(CreateObject<CWorld>(Param, new CWorld()));
		World = Candidate.get();
		RenderingEngine->World = World;
		if (!World->LoadPlayLevel(std::move(Snapshot), Error))
		{
			RestoreEditor();
			return false;
		}
		if (const auto* Project = FGameProject::GetActive(); Project &&
			!World->GetInputActions().Load(Project->FilePath.parent_path() / FInputActionMap::FileName, Error))
		{
			RestoreEditor();
			return false;
		}
		World->StartGameplay();
		if (!CompiledScript.Path.empty() && !World->StartProjectScript(CompiledScript.Path, Error))
		{
			RestoreEditor();
			return false;
		}
		World->GetCamera()->OnResize(Config.ClientWidth, Config.ClientHeight);
		if (!RenderingEngine->CommitSceneReplacementForPlay())
		{
			RestoreEditor();
			Error = "Could not finish loading Play render resources.";
			return false;
		}
	}
	catch (const std::exception& Exception)
	{
		RestoreEditor();
		Error = "Could not start Play: " + std::string(Exception.what());
		return false;
	}
	Candidate.release();
	GameplayScriptPath.swap(CompiledScript.Path);
	EditingRenderConfig = std::move(PreviousConfig);
	bPlayObjectsShutDown = false;
	try
	{
		World->InitializeLevelObjects();
	}
	catch (const std::exception& Exception)
	{
		std::string RestoreError;
		EndPlay(RestoreError);
		Error = "Could not initialize Play objects: " + std::string(Exception.what());
		if (!RestoreError.empty())
		{
			Error += " " + RestoreError;
		}
		return false;
	}
	Engine_Log("Play started in the current editor window (%p), %zu actors.", MainWindowHandle, World->GetActors().size());
	return true;
}

bool CWindowsEngine::EndPlay(std::string& Error)
{
	ResetViewportInputForLevelSwitch(MainWindowHandle);
	CWorld* PlayWorld = World;
	if (!bPlayObjectsShutDown)
	{
		bPlayObjectsShutDown = true;
		try
		{
			PlayWorld->ShutdownLevelObjects();
		}
		catch (const std::exception& Exception)
		{
			Engine_Log_Error("A Play shutdown callback failed: %s", Exception.what());
		}
	}
	auto& Config = *FEngineRenderConfig::GetRenderConfig();
	auto PlayConfig = Config;
	Config = *EditingRenderConfig;
	Config.ClientWidth = PlayConfig.ClientWidth;
	Config.ClientHeight = PlayConfig.ClientHeight;
	World = EditingWorld;
	RenderingEngine->World = World;
	if (!RenderingEngine->EndPlayScene())
	{
		World = PlayWorld;
		RenderingEngine->World = World;
		Config = std::move(PlayConfig);
		Error = "Could not restore the editor render resources after Play.";
		return false;
	}
	EditingWorld = nullptr;
	EditingRenderConfig.reset();
	delete PlayWorld;
	RemovePlayScriptSnapshot();
	World->SetLevelInputEnabled(true);
	Engine_Log("Play stopped in the current editor window (%p), %zu live objects.", MainWindowHandle, GObjects.size());
	return true;
}

void CWindowsEngine::RemovePlayScriptSnapshot()
{
	if (!GameplayScriptPath.empty())
	{
		std::error_code Ignored;
		std::filesystem::remove(GameplayScriptPath, Ignored);
		GameplayScriptPath.clear();
	}
}

bool CWindowsEngine::ProcessPlayTransition(std::string& Error)
{
	const auto Transition = std::exchange(PendingPlayTransition, EPlayTransition::None);
	if (Transition == EPlayTransition::None)
	{
		return true;
	}
	return Transition == EPlayTransition::Start ? BeginPlay(Error) : EndPlay(Error);
}

bool CWindowsEngine::VerifyPlayBaseline(std::string& Error)
{
	CWorld* OriginalWorld = World;
	const HWND OriginalWindow = MainWindowHandle;
	const auto Mesh = std::find_if(World->GetActors().begin(), World->GetActors().end(), [](GActorObject* Actor)
		{ return dynamic_cast<GMesh*>(Actor) && Actor->IsLevelActor(); });
	if (Mesh == World->GetActors().end())
	{
		Error = "Play baseline needs a Level with a mesh actor.";
		return false;
	}
	GActorObject* OriginalActor = *Mesh;
	auto* OriginalCamera = OriginalWorld->GetCamera();
	const auto StartPosition = OriginalActor->GetPosition();
	const auto StartCameraPosition = OriginalCamera->GetPosition();
	const auto SamePosition = [](const XMFLOAT3& A, const XMFLOAT3& B)
		{ return A.x == B.x && A.y == B.y && A.z == B.z; };
	XMFLOAT3 EditedPosition = StartPosition;
	EditedPosition.x += 0.25f;
	OriginalActor->SetPosition(EditedPosition);
	XMFLOAT3 EditedCameraPosition = StartCameraPosition;
	EditedCameraPosition.y += 0.25f;
	OriginalCamera->SetPosition(EditedCameraPosition);
	OriginalCamera->BuildViewMatrix(0.f);
	const auto EditedCameraDirection = OriginalCamera->GetForwardVector();
	const size_t OriginalObjectCount = GObjects.size();
	CLevel EditSnapshot;
	std::string EditState;
	if (!OriginalWorld->CapturePlayLevel(EditSnapshot, Error) || !EditSnapshot.MakeChangeSnapshot(EditState) ||
		!OriginalWorld->HasUnsavedLevelChanges())
	{
		if (Error.empty()) { Error = "Could not create the unsaved editor baseline state."; }
		return false;
	}
	for (int Cycle = 1; Cycle <= 2; ++Cycle)
	{
		if (!QueuePlay(Error) || !ProcessPlayTransition(Error))
		{
			return false;
		}
		const auto PlayActor = std::find_if(World->GetActors().begin(), World->GetActors().end(), [&](GActorObject* Actor)
			{ return Actor->GetName() == OriginalActor->GetName(); });
		auto* PlayCamera = World->GetCamera();
		if (!IsPlaying() || World == OriginalWorld || MainWindowHandle != OriginalWindow ||
			PlayActor == World->GetActors().end() || *PlayActor == OriginalActor ||
			!SamePosition((*PlayActor)->GetPosition(), EditedPosition) ||
			!SamePosition(PlayCamera->GetPosition(), EditedCameraPosition))
		{
			Error = "Play did not create an isolated copy of the unsaved Level in the same window.";
			return false;
		}
		std::string BlockedSwitch;
		if (QueueLevelSwitch(StartupLevelPath, BlockedSwitch))
		{
			Error = "Play unexpectedly allowed switching the editor Level.";
			return false;
		}
		MouseDownDelegate.Broadcast(0, 0);
		MouseMoveDelegate.Broadcast(32, 8);
		MouseUpDelegate.Broadcast(32, 8);
		XMFLOAT3 PlayPosition = EditedPosition;
		PlayPosition.x += 10.f;
		(*PlayActor)->SetPosition(PlayPosition);
		constexpr float FrameDelta = 1.f / 60.f;
		UpdateGameplayInput(*World, {}, FrameDelta);
		TickSceneObjects(FrameDelta);
		UpdateLevelBaselineViewport();
		RenderingEngine->UpdateCalculations(FrameDelta, LightingBaselineViewport);
		RenderingEngine->Tick(FrameDelta);
		if (RenderingEngine->GetLightingBaselineResult() == 1 ||
			SamePosition(PlayCamera->GetForwardVector(), EditedCameraDirection) ||
			!SamePosition(OriginalCamera->GetForwardVector(), EditedCameraDirection) ||
			!SamePosition(OriginalActor->GetPosition(), EditedPosition))
		{
			Error = "Play did not isolate viewport input and scene edits from the editor world.";
			return false;
		}
		if (World->ConsumeLevelRestartRequest())
		{
			if (!RestartGameplay(Error))
			{
				return false;
			}
			auto* RestartedActor = World->FindUniqueLevelActor(OriginalActor->GetName());
			if (!IsPlaying() || World == OriginalWorld || MainWindowHandle != OriginalWindow || !RestartedActor ||
				!SamePosition(RestartedActor->GetPosition(), EditedPosition) ||
				!SamePosition(OriginalActor->GetPosition(), EditedPosition))
			{
				Error = "Restart did not restore the Play snapshot in the same window.";
				return false;
			}
		}
		if (!QueueStop(Error) || !ProcessPlayTransition(Error))
		{
			return false;
		}
		CLevel RestoredSnapshot;
		std::string RestoredState;
		if (IsPlaying() || World != OriginalWorld || MainWindowHandle != OriginalWindow || GObjects.size() != OriginalObjectCount ||
			!SamePosition(OriginalCamera->GetPosition(), EditedCameraPosition) ||
			!SamePosition(OriginalCamera->GetForwardVector(), EditedCameraDirection) ||
			!World->HasUnsavedLevelChanges() || !World->CapturePlayLevel(RestoredSnapshot, Error) ||
			!RestoredSnapshot.MakeChangeSnapshot(RestoredState) || RestoredState != EditState)
		{
			Error = "Stop did not restore the original unsaved editor state and object count.";
			return false;
		}
		Engine_Log("Play baseline verified cycle %d in window %p, %zu editor objects restored.",
			Cycle, MainWindowHandle, OriginalObjectCount);
	}
	OriginalActor->SetPosition(StartPosition);
	OriginalCamera->SetPosition(StartCameraPosition);
	OriginalCamera->BuildViewMatrix(0.f);
	UpdateLevelBaselineViewport();
	return true;
}

bool CWindowsEngine::SwitchLevel(const std::filesystem::path& Path, std::string& Error)
{
	auto& Config = *FEngineRenderConfig::GetRenderConfig();
	const auto PreviousConfig = Config;
	if (!RenderingEngine->BeginSceneReplacement())
	{
		Error = "Could not begin loading the Level on the current renderer.";
		return false;
	}
	CWorld* PreviousWorld = World;
	std::unique_ptr<CWorld> Candidate;
	const auto RestorePreviousScene = [&]()
	{
		World = PreviousWorld;
		RenderingEngine->World = PreviousWorld;
		Config = PreviousConfig;
		RenderingEngine->CancelSceneReplacement();
	};
	try
	{
		EngineDebug::FScopedRenderErrorRecovery RecoverRenderErrors;
		BUILD_OBJECT_PARAMETERS_BY_NO_COMPONENT(, this);
		Candidate.reset(CreateObject<CWorld>(Param, new CWorld()));
		World = Candidate.get();
		RenderingEngine->World = World;
		if (!World->LoadLevel(Path, Error))
		{
			RestorePreviousScene();
			return false;
		}
		World->GetCamera()->OnResize(Config.ClientWidth, Config.ClientHeight);
		if (EditorEngine && !bLightingBaseline)
		{
			EditorEngine->InitializeOperationHandles(*World, false);
		}
		if (!RenderingEngine->CommitSceneReplacement())
		{
			RestorePreviousScene();
			Error = "Could not finish loading the Level's render resources.";
			return false;
		}
	}
	catch (const std::exception& Exception)
	{
		RestorePreviousScene();
		Error = "Could not load the Level: " + std::string(Exception.what());
		return false;
	}
	Candidate.release();
	ResetViewportInputForLevelSwitch(MainWindowHandle);
	if (EditorEngine && !bLightingBaseline)
	{
		EditorEngine->ResetLevelSelection();
		EditorEngine->BindLevelOperationHandles(*World);
	}
	delete PreviousWorld;
	World->InitializeLevelObjects();
	World->RememberLevelState();
	const auto* Project = FGameProject::GetActive();
	const auto Prefix = Project ? L"GYEngine - " + Project->FilePath.stem().wstring() + L" - " : L"GYEngine - ";
	const auto Title = Prefix + Path.stem().wstring();
	SetWindowTextW(MainWindowHandle, Title.c_str());
	if (bLightingBaseline)
	{
		UpdateLevelBaselineViewport();
	}
	Engine_Log("Level switched in the current window (%p), %zu live objects: %s",
		MainWindowHandle, GObjects.size(), Path.filename().u8string().c_str());
	return true;
}
#endif

bool CWindowsEngine::RestartGameplay(std::string& Error)
{
	CWorld* PreviousWorld = World;
	auto& Config = *FEngineRenderConfig::GetRenderConfig();
	auto PreviousConfig = Config;
	std::unique_ptr<CWorld> Candidate;
	const auto RestorePreviousScene = [&]()
	{
		World = PreviousWorld;
		RenderingEngine->World = PreviousWorld;
		Config = std::move(PreviousConfig);
		RenderingEngine->CancelSceneReplacement();
	};

	try
	{
		EngineDebug::FScopedRenderErrorRecovery RecoverRenderErrors;
		if (!RenderingEngine->BeginSceneReplacement(true))
		{
			Error = "Could not prepare render resources for the Level restart.";
			return false;
		}
		BUILD_OBJECT_PARAMETERS_BY_NO_COMPONENT(, this);
		Candidate.reset(CreateObject<CWorld>(Param, new CWorld()));
		World = Candidate.get();
		RenderingEngine->World = World;
		if (!World->LoadGameplayRestartFrom(*PreviousWorld, Error))
		{
			RestorePreviousScene();
			return false;
		}
		World->StartGameplay();
		if (!GameplayScriptPath.empty() && !World->StartProjectScript(GameplayScriptPath, Error))
		{
			RestorePreviousScene();
			return false;
		}
		World->GetCamera()->OnResize(Config.ClientWidth, Config.ClientHeight);
		World->InitializeLevelObjects();
		if (!RenderingEngine->CommitSceneReplacement())
		{
			RestorePreviousScene();
			Error = "Could not finish loading render resources for the Level restart.";
			return false;
		}
	}
	catch (const std::exception& Exception)
	{
		RestorePreviousScene();
		Error = "Could not restart the Level: " + std::string(Exception.what());
		return false;
	}

	Candidate.release();
	PreviousWorld->ShutdownLevelObjects();
	delete PreviousWorld;
	ResetViewportInputForLevelSwitch(MainWindowHandle);
	if (bLightingBaseline)
	{
		UpdateLevelBaselineViewport();
	}
	Engine_Log("Gameplay Level restarted in the current window (%p), %zu actors.", MainWindowHandle,
		World->GetActors().size());
	return true;
}

bool CWindowsEngine::ProcessGameplayRestart()
{
	if (!World || !World->ConsumeLevelRestartRequest())
	{
		return false;
	}
	std::string Error;
	if (!RestartGameplay(Error))
	{
		Engine_Log_Error("Gameplay Level restart failed: %s", Error.c_str());
#if EDITOR_ENGINE
		if (EditorEngine && !bLightingBaseline)
		{
			EditorEngine->ReportLevelSwitchError(std::move(Error));
		}
#endif
	}
	return true;
}

void CWindowsEngine::UpdateLevelBaselineViewport()
{
	auto* Camera = World->GetCamera();
	const auto Position = Camera->GetPosition();
	LightingBaselineViewport.ViewPosition = XMFLOAT4(Position.x, Position.y, Position.z, 1.f);
	LightingBaselineViewport.ViewMatrix = Camera->ViewMatrix;
	XMStoreFloat4x4(&LightingBaselineViewport.ProjectMatrix,
		XMMatrixPerspectiveFovLH(Camera->GetFOV(), static_cast<float>(LightingBaselineWidth) / LightingBaselineHeight, 1.f, 10000.f));
}

void CWindowsEngine::Tick(float DeltaTime)
{
#if EDITOR_ENGINE
	if (bPlayBaseline && !bPlayBaselineVerified)
	{
		std::string PlayError;
		if (!VerifyPlayBaseline(PlayError))
		{
			Engine_Log_Error("Play baseline failed: %s", PlayError.c_str());
			PostQuitMessage(1);
			return;
		}
		bPlayBaselineVerified = true;
	}
	const bool bActorEdit = PendingActorEdit.has_value();
	if (bActorEdit)
	{
		auto Request = std::move(*PendingActorEdit);
		PendingActorEdit.reset();
		std::string EditError;
		if (!EditActorInLevel(Request, EditError))
		{
			Engine_Log_Error("Level actor edit failed: %s", EditError.c_str());
			EditorEngine->ReportLevelSwitchError(std::move(EditError));
		}
	}
	const bool bPlayTransition = HasPendingPlayTransition();
	if (bPlayTransition)
	{
		std::string PlayError;
		if (!ProcessPlayTransition(PlayError))
		{
			Engine_Log_Error("Play transition failed: %s", PlayError.c_str());
			if (EditorEngine && !bLightingBaseline)
			{
				EditorEngine->ReportLevelSwitchError(std::move(PlayError));
			}
		}
	}
	// Rendering resource preparation may block longer than a frame. Do not
	// pass that interval to either world's animation or input on transition.
	if (bActorEdit || bPlayTransition || bDiscardPlayTransitionDelta)
	{
		DeltaTime = 0.f;
	}
	bDiscardPlayTransitionDelta = bPlayTransition || bActorEdit;

	std::string SwitchError;
	if (bLightingBaseline && bBaselineFrameDrawn && NextBaselineLevelSwitch < BaselineLevelSwitches.size())
	{
		QueueLevelSwitch(BaselineLevelSwitches[NextBaselineLevelSwitch++], SwitchError);
	}
	if (!PendingLevelPath.empty())
	{
		auto Path = std::exchange(PendingLevelPath, {});
		SwitchLevel(Path, SwitchError);
	}
	if (!SwitchError.empty())
	{
		Engine_Log_Error("Level switch failed: %s", SwitchError.c_str());
		if (EditorEngine && !bLightingBaseline)
		{
			EditorEngine->ReportLevelSwitchError(std::move(SwitchError));
		}
	}
#endif
	const bool bRestart = ProcessGameplayRestart();
	if (bRestart || bDiscardRestartDelta)
	{
		DeltaTime = 0.f;
	}
	bDiscardRestartDelta = bRestart;
	if (bLightingBaseline)
	{
		constexpr float FixedDelta = 1.f / 60.f;
#if !EDITOR_ENGINE
		UpdateGameplayInput(*World, {}, FixedDelta);
		World->TickProjectScript(FixedDelta);
#endif
		RenderingEngine->UpdateCalculations(FixedDelta, LightingBaselineViewport);
		RenderingEngine->Tick(FixedDelta);
#if EDITOR_ENGINE
		bBaselineFrameDrawn = true;
#endif
		const int Result = RenderingEngine->GetLightingBaselineResult();
		if (Result >= 0)
		{
			PostQuitMessage(Result);
		}
		return;
	}

	if (IsIconic(MainWindowHandle))
	{
		// Keep pumping window messages while drawing is suspended.
		RenderingEngine->SuspendFramePerformance();
		Sleep(16);
		return;
	}

	if (World && DeltaTime > 0.f
#if EDITOR_ENGINE
		&& IsPlaying()
#endif
	)
	{
		UpdateGameplayInput(*World, ViewportInput::ConsumeKeyFrame(), DeltaTime);
	}
	TickSceneObjects(DeltaTime);

	if (World)
	{
		if (World->GetCamera())
		{
			FViewportInfo ViewportInfo;
			
			XMFLOAT3 ViewPosition = World->GetCamera()->GetPosition();
			ViewportInfo.ViewPosition = XMFLOAT4(ViewPosition.x, ViewPosition.y, ViewPosition.z, 1.f);
			
			ViewportInfo.ViewMatrix = World->GetCamera()->ViewMatrix;
			
			ViewportInfo.ProjectMatrix = World->GetCamera()->ProjectMatrix;
			
			RenderingEngine->UpdateCalculations(DeltaTime, ViewportInfo);

			RenderingEngine->Tick(DeltaTime);
		}
	}
}

void CWindowsEngine::TickSceneObjects(float DeltaTime)
{
	if (World)
	{
		World->TickProjectScript(DeltaTime);
	}
	for (auto* Object : GObjects)
	{
		if (!Object->IsTick())
		{
			continue;
		}
#if EDITOR_ENGINE
		if (EditingWorld)
		{
			const CCoreMinimalObject* Owner = Object;
			while (Owner && Owner != EditingWorld)
			{
				Owner = Owner->GetOuter();
			}
			if (Owner)
			{
				continue;
			}
		}
#endif
		Object->Tick(DeltaTime);
	}
}

void CWindowsEngine::OnResize(int InWidth, int InHeight)
{
	// guoyu:窗口创建阶段也可能收到尺寸消息，渲染器初始化完成后才允许重建缓冲区。
	if (!bRenderingReady || bLightingBaseline || InWidth < 2 || InHeight < 2)
	{
		return;
	}

	FEngineRenderConfig* RenderConfig = FEngineRenderConfig::GetRenderConfig();
	RenderConfig->ClientWidth = InWidth;
	RenderConfig->ClientHeight = InHeight;
	RenderingEngine->OnResize(InWidth, InHeight);
	if (World && World->GetCamera())
	{
		World->GetCamera()->OnResize(InWidth, InHeight);
	}
#if EDITOR_ENGINE
	if (EditorEngine)
	{
		EditorEngine->OnResize(InWidth, InHeight);
	}
#endif
}

int CWindowsEngine::PreShutdown()
{
#if EDITOR_ENGINE
	if (IsPlaying())
	{
		std::string PlayError;
		if (!EndPlay(PlayError))
		{
			Engine_Log_Error("Could not stop Play during shutdown: %s", PlayError.c_str());
		}
	}
#endif
	RenderingEngine->PreShutdown();

	Engine_Log("Engine post exit complete.");
	return 0;
}

int CWindowsEngine::Shutdown()
{
	RenderingEngine->Shutdown();

	Engine_Log("Engine exit complete.");
	return 0;
}

int CWindowsEngine::PostShutdown()
{
	FEngineRenderConfig::Destroy();
	RenderingEngine->PostShutdown();

	Engine_Log("Engine post exit complete.");
	return 0;
}

void CWindowsEngine::InitializeEnginePaths()
{
	auto CreateFileDirectory = [](const std::string& InPath)
	{
		std::string LogPath =
			FEnginePathHelper::ResolveAbsolutePath(
				InPath);
		//创建路径
		create_file_directory(LogPath.c_str());
	};

	//日志系统初始化
	CreateFileDirectory(FEnginePathHelper::GetEngineLogsPath());
#if EDITOR_ENGINE
	//Content
	CreateFileDirectory(FEnginePathHelper::GetEngineContentPath());

	//反射代码路径
	CreateFileDirectory(FEnginePathHelper::GetEngineCodeReflectionPath());

	wstring ShadersPathW = FEnginePathHelper::GetEngineShadersPath();
	char ShaderPath[1024] = { 0 };
	wchar_t_to_char(ShaderPath,1024, ShadersPathW.c_str());
	CreateFileDirectory(ShaderPath);

	CreateFileDirectory(FEnginePathHelper::GetEngineBinariesPath());
#endif
}

CMeshManage* CWindowsEngine::GetMeshManage() const
{
	return RenderingEngine->GetMeshManage();
}

bool CWindowsEngine::CreateMainWindow(FWinMainCommandParameters InParameters)
{
	// guoyu:先启用 DPI 感知，随后读取显示器工作区和真实客户区像素。
#if EDITOR_ENGINE
	ImGui_ImplWin32_EnableDpiAwareness();
#else
	using FSetThreadDpiAwarenessContext = DPI_AWARENESS_CONTEXT(WINAPI*)(DPI_AWARENESS_CONTEXT);
	const auto User32 = GetModuleHandleW(L"user32.dll");
	const auto SetThreadDpi = reinterpret_cast<FSetThreadDpiAwarenessContext>(
		GetProcAddress(User32, "SetThreadDpiAwarenessContext"));
	if (!SetThreadDpi || !SetThreadDpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
	{
		SetProcessDPIAware();
	}
#endif

	constexpr wchar_t EngineWindowName[] = L"GYEngine";

	//注册窗口
	WNDCLASSEXW WindowsClass = {};
	WindowsClass.cbSize = sizeof(WindowsClass);//该对象实际占用多大内存
	WindowsClass.cbClsExtra = 0;//是否需要额外空间
	WindowsClass.cbWndExtra = 0;//是否需要额外内存
	WindowsClass.hbrBackground = nullptr;//如果有设置哪就是GDI擦除
	WindowsClass.hCursor = LoadCursor(NULL, IDC_ARROW);//设置一个箭头光标
	WindowsClass.hIcon = nullptr; //应用程序放在磁盘上显示的图标
	WindowsClass.hIconSm = NULL;//应用程序显示在左上角的图标
	WindowsClass.hInstance = InParameters.HInstance; //窗口实例
	WindowsClass.lpszClassName = EngineWindowName;//窗口名字
	WindowsClass.lpszMenuName = nullptr;//
	WindowsClass.style = CS_VREDRAW | CS_HREDRAW;//怎么绘制窗口 垂直和水平重绘
	WindowsClass.lpfnWndProc = EngineWindowProc;//消息处理函数

	//注册窗口
	const ATOM RegisterAtom = RegisterClassExW(&WindowsClass);
	if (!RegisterAtom)
	{
		const DWORD Error = GetLastError();
		Engine_Log_Error("RegisterClassExW failed (Win32 error %lu).", Error);
		MessageBox(nullptr, L"Could not register the GYEngine window.", L"GYEngine", MB_OK | MB_ICONERROR);
		return false;
	}

	const DWORD WindowStyle = bLightingBaseline ? WS_POPUP : WS_OVERLAPPEDWINDOW;
	FEngineRenderConfig* RenderConfig = FEngineRenderConfig::GetRenderConfig();
	RECT RestoreBounds = { 0, 0, RenderConfig->ClientWidth, RenderConfig->ClientHeight };
	if (!AdjustWindowRect(&RestoreBounds, WindowStyle, FALSE))
	{
		const DWORD Error = GetLastError();
		Engine_Log_Error("AdjustWindowRect failed (Win32 error %lu).", Error);
		return false;
	}

	int WindowWidth = RestoreBounds.right - RestoreBounds.left;
	int WindowHeight = RestoreBounds.bottom - RestoreBounds.top;
	int WindowX = CW_USEDEFAULT;
	int WindowY = CW_USEDEFAULT;

	POINT CursorPosition = {};
	const HMONITOR StartupMonitor = GetCursorPos(&CursorPosition)
		? MonitorFromPoint(CursorPosition, MONITOR_DEFAULTTONEAREST)
		: MonitorFromPoint(POINT{}, MONITOR_DEFAULTTOPRIMARY);
	MONITORINFO MonitorInfo = {};
	MonitorInfo.cbSize = sizeof(MonitorInfo);
	RECT WorkArea = {};
	if (GetMonitorInfoW(StartupMonitor, &MonitorInfo))
	{
		WorkArea = MonitorInfo.rcWork;
	}
	else
	{
		SystemParametersInfoW(SPI_GETWORKAREA, 0, &WorkArea, 0);
	}

	const int WorkWidth = WorkArea.right - WorkArea.left;
	const int WorkHeight = WorkArea.bottom - WorkArea.top;
	if (bLightingBaseline)
	{
		WindowX = 0;
		WindowY = 0;
	}
	else if (WorkWidth > 0 && WorkHeight > 0)
	{
		// guoyu:用工作区确定启动屏幕，并为取消最大化保留居中的窗口位置。
		WindowWidth = WorkWidth * 4 / 5;
		WindowHeight = WorkHeight * 4 / 5;
		WindowX = WorkArea.left + (WorkWidth - WindowWidth) / 2;
		WindowY = WorkArea.top + (WorkHeight - WindowHeight) / 2;
	}

#if EDITOR_ENGINE
	std::wstring WindowTitle = !StartupLevelPath.empty()
		? L"GYEngine - " + StartupLevelPath.stem().wstring()
		: bNewLevel ? L"GYEngine - Untitled Level"
		: bTestScene ? GetTestSceneWindowTitle(LightingScene) : EngineWindowName;
	if (const auto* Project = FGameProject::GetActive())
	{
		WindowTitle = L"GYEngine - " + Project->FilePath.stem().wstring() + L" - " +
			(StartupLevelPath.empty() ? std::wstring(L"Untitled Level") : StartupLevelPath.stem().wstring());
	}
	const bool bShowWindow = !bLightingBaseline && LevelExportPath.empty();
#else
	const std::wstring WindowTitle = L"GYGame - " + StartupLevelPath.stem().wstring();
	const bool bShowWindow = !bLightingBaseline;
#endif
	MainWindowHandle = CreateWindowExW(
		0, EngineWindowName, WindowTitle.c_str(), WindowStyle,
		WindowX, WindowY, WindowWidth, WindowHeight,
		nullptr, nullptr, InParameters.HInstance, nullptr);
	if (!MainWindowHandle)
	{
		const DWORD Error = GetLastError();
		Engine_Log_Error("CreateWindowExW failed (Win32 error %lu).", Error);
		MessageBox(nullptr, L"Could not create the GYEngine window.", L"GYEngine", MB_OK | MB_ICONERROR);
		return false;
	}

	if (bShowWindow)
	{
		ShowWindow(MainWindowHandle, SW_SHOWMAXIMIZED);
		if (!IsZoomed(MainWindowHandle))
		{
			// 第一次调用可能由启动器提供的 STARTUPINFO 覆盖。
			ShowWindow(MainWindowHandle, SW_SHOWMAXIMIZED);
		}
		UpdateWindow(MainWindowHandle);
	}

	RECT ClientRect = {};
	if (!GetClientRect(MainWindowHandle, &ClientRect))
	{
		const DWORD Error = GetLastError();
		Engine_Log_Error("GetClientRect failed (Win32 error %lu).", Error);
		return false;
	}

	RenderConfig->ClientWidth = ClientRect.right - ClientRect.left;
	RenderConfig->ClientHeight = ClientRect.bottom - ClientRect.top;
	if (RenderConfig->ClientWidth < 2 || RenderConfig->ClientHeight < 2)
	{
		Engine_Log_Error("The GYEngine window has an invalid client size (%d x %d).",
			RenderConfig->ClientWidth, RenderConfig->ClientHeight);
		return false;
	}

	if (bLightingBaseline && (RenderConfig->ClientWidth != LightingBaselineWidth ||
		RenderConfig->ClientHeight != LightingBaselineHeight))
	{
		Engine_Log_Error("Could not create the fixed-size lighting baseline render surface.");
		return false;
	}
	Engine_Log("Initial client size: %d x %d.", RenderConfig->ClientWidth, RenderConfig->ClientHeight);

	const HMONITOR ActiveMonitor = MonitorFromWindow(MainWindowHandle, MONITOR_DEFAULTTONEAREST);
	if (GetMonitorInfoW(ActiveMonitor, &MonitorInfo))
	{
		WorkArea = MonitorInfo.rcWork;
	}
	Engine_Log("Window work area: %ld x %ld at (%ld, %ld), DPI: %u, maximized: %s.",
		WorkArea.right - WorkArea.left, WorkArea.bottom - WorkArea.top, WorkArea.left, WorkArea.top,
		GetDpiForWindow(MainWindowHandle), IsZoomed(MainWindowHandle) ? "yes" : "no");

	return true;
}

#endif
