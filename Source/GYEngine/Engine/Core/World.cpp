#include "World.h"
#include "Camera.h"
#include "IndoorBakeRecipe.h"
#include "../Core/Construction/MacroConstruction.h"
#include "../Config/EngineRenderConfig.h"
#include "../Debug/Log/SimpleLog.h"
#include "Core/Path/EnginePath.h"

namespace
{
	template<class FDestination, class FSource>
	void CopyLevelLighting(FDestination& Destination, const FSource& Source)
	{
		Destination.bEnableSSAO = Source.bEnableSSAO;
		Destination.bIndoorLightingScene = Source.bIndoorLightingScene;
		Destination.bEnableIndoorBounce = Source.bEnableIndoorBounce;
		Destination.bUseAlternateIndoorLayout = Source.bUseAlternateIndoorLayout;
		Destination.bEnableCascadedShadows = Source.bEnableCascadedShadows;
		Destination.bEnableSoftShadows = Source.bEnableSoftShadows;
		Destination.bEnablePointShadowFiltering = Source.bEnablePointShadowFiltering;
		Destination.bEnableVolumetricLighting = Source.bEnableVolumetricLighting;
		Destination.bEnableScreenSpaceReflections = Source.bEnableScreenSpaceReflections;
		Destination.bEnableScreenSpaceIndirectLighting = Source.bEnableScreenSpaceIndirectLighting;
		Destination.bEnableLocalReflectionProbes = Source.bEnableLocalReflectionProbes;
		Destination.SkyTextureKey = Source.SkyTextureKey;
	}

	bool GetProjectBakePath(const std::filesystem::path& Path,
		std::filesystem::path& Absolute, std::filesystem::path& Relative)
	{
		std::error_code Error;
		const auto Root = std::filesystem::canonical(FEnginePathHelper::GetEngineRootPath(), Error);
		if (Error)
		{
			return false;
		}
		Absolute = std::filesystem::weakly_canonical(Root / Path, Error);
		Relative = Absolute.lexically_relative(Root);
		return !Error && !Relative.empty() && *Relative.begin() != L".." &&
			Relative.extension() == L".dds";
	}
}

CWorld::CWorld()
{
	BUILD_OBJECT_PARAMETERS_BY_NO_COMPONENT(, this);
	Camera = CreateObject<GCamera>(Param, new GCamera());

	Camera->SetPosition(XMFLOAT3(0.f, 0.f, -50.f));
}

CWorld::~CWorld()
{
	const auto Objects = CollectLevelObjects();
	for (auto It = Objects.rbegin(); It != Objects.rend(); ++It)
	{
		(*It)->ReleaseInstanceReflection();
		delete *It;
	}
	ReleaseInstanceReflection();
}

std::vector<CCoreMinimalObject*> CWorld::CollectLevelObjects() const
{
	std::vector<CCoreMinimalObject*> Objects;
	for (auto* Object : GObjects)
	{
		for (auto* Owner = Object->GetOuter(); Owner; Owner = Owner->GetOuter())
		{
			if (Owner == this)
			{
				Objects.push_back(Object);
				break;
			}
		}
	}
	return Objects;
}

void CWorld::InitializeLevelObjects()
{
	for (auto* Object : CollectLevelObjects())
	{
		Object->OnInitialize();
	}
}

bool CWorld::HasUnsavedLevelChanges() const
{
	CLevel Snapshot;
	std::string Error;
	std::string State;
	return !CaptureLevel(Snapshot, Error) || !Snapshot.MakeChangeSnapshot(State) || State != SavedSceneState;
}

void CWorld::RememberLevelState()
{
	CLevel Snapshot;
	std::string Error;
	SavedSceneState.clear();
	if (CaptureLevel(Snapshot, Error))
	{
		Snapshot.MakeChangeSnapshot(SavedSceneState);
	}
}

bool CWorld::CaptureLevel(CLevel& Snapshot, std::string& Error) const
{
	if (!Snapshot.Capture(*this, Error))
	{
		return false;
	}
	auto& Settings = Snapshot.Settings;
	Settings.CameraPosition = Camera->GetPosition();
	Settings.CameraForward = Camera->GetForwardVector();
	Settings.CameraUp = Camera->GetUPVector();
	const auto& Config = *FEngineRenderConfig::GetRenderConfig();
	CopyLevelLighting(Settings, Config);

	const auto& BakePath = Config.IndoorBouncePath.empty()
		? ActiveLevel.Settings.IndoorBouncePath : Config.IndoorBouncePath;
	if (!BakePath.empty())
	{
		std::filesystem::path Absolute;
		if (!GetProjectBakePath(BakePath, Absolute, Settings.IndoorBouncePath))
		{
			Error = "The indoor bake must be a DDS inside this project.";
			return false;
		}
	}
	return true;
}

bool CWorld::SaveLevel(const std::filesystem::path& Path, std::string& Error, bool bReplaceExisting)
{
	CLevel Snapshot;
	if (!CaptureLevel(Snapshot, Error))
	{
		return false;
	}
	auto& Settings = Snapshot.Settings;
	if (!Settings.IndoorBouncePath.empty())
	{
		const auto Absolute = std::filesystem::path(FEnginePathHelper::GetEngineRootPath()) / Settings.IndoorBouncePath;
		FIndoorBakeBounds Bounds;
		std::string BakeError;
		if (Settings.bEnableIndoorBounce && !FIndoorBakeRecipe::ValidateBundle(*this, Absolute, Bounds, BakeError))
		{
			Settings.bEnableIndoorBounce = false;
			Engine_Log_Warning("Saved the Level with its indoor bake disabled: %s", BakeError.c_str());
		}
	}
	else if (Settings.bEnableIndoorBounce)
	{
		Settings.bEnableIndoorBounce = Settings.bIndoorLightingScene &&
			FIndoorBakeRecipe::MatchesBuiltInLayout(*this, Settings.bUseAlternateIndoorLayout);
		if (!Settings.bEnableIndoorBounce)
		{
			Engine_Log_Warning("Saved the Level with its preset indoor bake disabled because the layout or lighting changed.");
		}
	}

	std::error_code PathError;
	const auto AbsolutePath = std::filesystem::absolute(Path, PathError);
	if (PathError || _wcsicmp(AbsolutePath.extension().c_str(), CLevel::FileExtension) != 0)
	{
		Error = "Choose a valid .gylevel file.";
		return false;
	}
	if (!Snapshot.Save(AbsolutePath, Error, bReplaceExisting))
	{
		return false;
	}
	ActiveLevel = std::move(Snapshot);
	LevelPath = AbsolutePath;
	RememberLevelState();
	return true;
}

bool CWorld::LoadLevel(const std::filesystem::path& Path, std::string& Error)
{
	if (!ActorObjects.empty() || !LevelPath.empty())
	{
		Error = "Open the Level in a fresh world.";
		return false;
	}
	CLevel LoadedLevel;
	if (!LoadedLevel.Load(Path, Error) || !LoadedLevel.Populate(*this, Error))
	{
		return false;
	}
	const auto& Settings = LoadedLevel.Settings;
	auto& Config = *FEngineRenderConfig::GetRenderConfig();
	CopyLevelLighting(Config, Settings);
	Config.bUseBuiltInIndoorBounce = false;
	Config.IndoorBouncePath.clear();
	if (!Settings.IndoorBouncePath.empty())
	{
		FIndoorBakeBounds Bounds;
		std::string BakeError = "Invalid project-relative bake path.";
		std::filesystem::path Absolute;
		std::filesystem::path Relative;
		if (GetProjectBakePath(Settings.IndoorBouncePath, Absolute, Relative) &&
			FIndoorBakeRecipe::ValidateBundle(*this, Absolute, Bounds, BakeError))
		{
			Config.IndoorBouncePath = std::move(Absolute);
			Config.bIndoorLightingScene = true;
		}
		else
		{
			Engine_Log_Warning("Opened the Level with its indoor bake disabled: %s", BakeError.c_str());
		}
	}
	else if (Config.bIndoorLightingScene)
	{
		Config.bUseBuiltInIndoorBounce = FIndoorBakeRecipe::MatchesBuiltInLayout(*this, Config.bUseAlternateIndoorLayout);
	}
	Config.bEnableIndoorBounce = Config.bEnableIndoorBounce &&
		(Config.bUseBuiltInIndoorBounce || !Config.IndoorBouncePath.empty());
	Camera->SetPosition(Settings.CameraPosition);
	Camera->GetForwardVector() = Settings.CameraForward;
	Camera->GetUPVector() = Settings.CameraUp;
	XMStoreFloat3(&Camera->GetRightVector(), XMVector3Normalize(XMVector3Cross(
		XMLoadFloat3(&Settings.CameraUp), XMLoadFloat3(&Settings.CameraForward))));
	Camera->BuildViewMatrix(0.f);
	ActiveLevel = std::move(LoadedLevel);
	LevelPath = Path;
	return true;
}
