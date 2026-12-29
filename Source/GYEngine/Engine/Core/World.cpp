#include "World.h"
#include "Camera.h"
#include "GameProject.h"
#include "IndoorBakeRecipe.h"
#include "../Actor/CameraActor.h"
#include "../Actor/Pawn.h"
#include "../Component/TransformationComponent.h"
#include "../Core/Construction/MacroConstruction.h"
#include "../Config/EngineRenderConfig.h"
#include "../Debug/Log/SimpleLog.h"
#include "Core/Path/EnginePath.h"
#if EDITOR_ENGINE
#include "../Actor/TriggerVolume.h"
#include "../Actor/Light/ParallelLight.h"
#include "../Actor/Light/PointLight.h"
#include "../Actor/Light/RectLight.h"
#include "../Actor/Light/SpotLight.h"
#include "../Actor/Sky/Sky.h"
#include "../Component/InputComponent.h"
#include "../Component/Light/Core/LightComponent.h"
#include "../Component/Mesh/Core/MeshComponent.h"
#include "../Mesh/Core/Material/Material.h"
#endif

#include <algorithm>
#include <limits>
#include <utility>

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
		Destination.SkyLightIntensity = Source.SkyLightIntensity;
		Destination.SkyTextureKey = Source.SkyTextureKey;
	}

	bool GetProjectBakePath(const std::filesystem::path& Path,
		std::filesystem::path& Absolute, std::filesystem::path& Relative)
	{
		std::error_code Error;
		const auto Root = std::filesystem::canonical(FEnginePathHelper::GetProjectRootPath(), Error);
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
	ProjectScript.reset();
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
	bLevelObjectsInitialized = true;
}

bool CWorld::SetStartupActor(GActorObject* Actor, bool bEnabled)
{
	if (!Actor || std::find(ActorObjects.begin(), ActorObjects.end(), Actor) == ActorObjects.end())
	{
		return false;
	}
	if (auto* Pawn = dynamic_cast<GPawn*>(Actor))
	{
		Pawn->bAutoPossess = bEnabled;
		if (bEnabled)
		{
			for (auto* Object : ActorObjects)
			{
				if (auto* Other = dynamic_cast<GPawn*>(Object))
				{
					Other->bAutoPossess = Other == Pawn;
				}
			}
		}
		return true;
	}
	if (auto* SceneCamera = dynamic_cast<GCameraActor*>(Actor))
	{
		SceneCamera->bStartupCamera = bEnabled;
		if (bEnabled)
		{
			for (auto* Object : ActorObjects)
			{
				if (auto* Other = dynamic_cast<GCameraActor*>(Object))
				{
					Other->bStartupCamera = Other == SceneCamera;
				}
			}
		}
		return true;
	}
	return false;
}

void CWorld::StartGameplay()
{
	PlayerController.Initialize();
	bGameplayPaused = false;
	bGameplayStarted = true;
}

bool CWorld::RequestLevelRestart()
{
	if (!bGameplayStarted)
	{
		return false;
	}
	GameplayLevelRequest.clear();
	bRestartRequested = true;
	return true;
}

bool CWorld::ConsumeLevelRestartRequest()
{
	return std::exchange(bRestartRequested, false);
}

bool CWorld::LoadGameplayRestartFrom(const CWorld& Previous, std::string& Error)
{
	InputActions = Previous.InputActions;
	InputActions.Reset();
#if EDITOR_ENGINE
	return LoadPlayLevel(Previous.ActiveLevel.Clone(), Error, Previous.LevelPath);
#else
	return PopulateLevel(Previous.ActiveLevel.Clone(), Previous.LevelPath, Error);
#endif
}

bool CWorld::RequestGameplayLevel(std::string_view ContentPath)
{
	if (!bGameplayStarted || ContentPath.empty() || ContentPath.size() > 1024 ||
		std::any_of(ContentPath.begin(), ContentPath.end(), [](unsigned char Byte)
			{ return Byte < 32 || Byte == 127 || Byte == ':'; }))
	{
		return false;
	}
	const auto Path = std::filesystem::u8path(ContentPath.begin(), ContentPath.end());
	if (Path.has_root_path() || _wcsicmp(Path.extension().c_str(), CLevel::FileExtension) != 0 ||
		std::any_of(Path.begin(), Path.end(), [](const auto& Piece) { return Piece == L".." || Piece == L"."; }))
	{
		return false;
	}
	GameplayLevelRequest = Path.generic_u8string();
	bRestartRequested = false;
	return true;
}

std::string CWorld::ConsumeGameplayLevelRequest()
{
	return std::exchange(GameplayLevelRequest, {});
}

bool CWorld::LoadGameplayDestinationFrom(const CWorld& Previous, const std::filesystem::path& AbsoluteLevelPath,
	std::string& Error)
{
	InputActions = Previous.InputActions;
	InputActions.Reset();
#if EDITOR_ENGINE
	if (!FGameProject::IsProjectLevel(AbsoluteLevelPath, true))
	{
		Error = "Open a Level inside the active project's Content folder.";
		return false;
	}
	CLevel Snapshot;
	return Snapshot.Load(AbsoluteLevelPath, Error) && LoadPlayLevel(std::move(Snapshot), Error, AbsoluteLevelPath);
#else
	return LoadLevel(AbsoluteLevelPath, Error);
#endif
}

GActorObject* CWorld::FindUniqueLevelActor(std::string_view Name) const
{
	if (Name.empty())
	{
		return nullptr;
	}
	GActorObject* Match = nullptr;
	for (auto* Actor : ActorObjects)
	{
		if (Actor && Actor->IsLevelActor() && !Actor->IsPeriodOfDestruction() && Actor->GetName() == Name)
		{
			if (Match)
			{
				return nullptr;
			}
			Match = Actor;
		}
	}
	return Match;
}

GActorObject* CWorld::FindLevelActorById(std::uint64_t ActorId) const
{
	if (ActorId == 0)
	{
		return nullptr;
	}
	const auto Found = std::find_if(ActorObjects.begin(), ActorObjects.end(), [ActorId](const GActorObject* Actor)
	{
		return Actor && Actor->GetActorId() == ActorId && Actor->IsLevelActor() && !Actor->IsPeriodOfDestruction();
	});
	return Found != ActorObjects.end() ? *Found : nullptr;
}

GActorObject* CWorld::SpawnRuntimeActor(std::string_view Name)
{
	if (!bGameplayStarted || ActorObjects.size() >= CLevel::MaximumActorCount || Name.empty() || Name.size() > 1024 ||
		std::any_of(Name.begin(), Name.end(), [](unsigned char Byte) { return Byte < 32 || Byte == 127; }) ||
		std::any_of(ActorObjects.begin(), ActorObjects.end(), [Name](const GActorObject* Actor)
			{ return Actor && Actor->GetName() == Name; }))
	{
		return nullptr;
	}
	// Keep transient handles distinct even across Play/Stop and world restarts.
	static std::uint64_t NextRuntimeId = CLevel::FirstRuntimeActorId;
	if (NextRuntimeId == (std::numeric_limits<std::uint64_t>::max)())
	{
		return nullptr;
	}
	FCreateObjectParam Parameters;
	Parameters.Outer = this;
	auto* Actor = CreateObject<GActorObject>(Parameters, new GActorObject());
	Actor->Rename(std::string(Name));
	Actor->ActorId = NextRuntimeId++;
	Actor->bRuntimeActor = true;
	ActorObjects.push_back(Actor);
	if (bLevelObjectsInitialized)
	{
		Actor->OnInitialize();
		Actor->GetRootComponent()->OnInitialize();
	}
	return Actor;
}

bool CWorld::DestroyRuntimeActor(std::uint64_t ActorId)
{
	auto* Actor = FindLevelActorById(ActorId);
	if (!bGameplayStarted || !Actor || !Actor->IsRuntimeActor())
	{
		return false;
	}
	auto* Root = Actor->GetRootComponent();
	PlayerController.OnActorRemoved(*Actor);
	ActorObjects.erase(std::find(ActorObjects.begin(), ActorObjects.end(), Actor));
	if (bLevelObjectsInitialized)
	{
		try
		{
			Root->OnShutdown();
			Actor->OnShutdown();
		}
		catch (const std::exception& Exception)
		{
			Engine_Log_Error("Runtime actor shutdown failed: %s", Exception.what());
		}
	}
	Root->ReleaseInstanceReflection();
	delete Root;
	Actor->ReleaseInstanceReflection();
	delete Actor;
	return true;
}

bool CWorld::StartProjectScript(const std::filesystem::path& ScriptPath, std::string& Error)
{
	if (ProjectScript)
	{
		Error = "A game script is already running in this world.";
		return false;
	}
	try
	{
		auto Script = std::make_unique<FProjectScript>();
		if (!Script->Start(*this, ScriptPath, Error))
		{
			return false;
		}
		ProjectScript = std::move(Script);
		return true;
	}
	catch (const std::exception& Exception)
	{
		Error = "Could not start the game script: " + std::string(Exception.what());
		return false;
	}
}

void CWorld::TickProjectScript(float DeltaSeconds)
{
	if (!ProjectScript || !(DeltaSeconds > 0.f))
	{
		return;
	}
	std::string Error;
	try
	{
		if (ProjectScript->Tick(DeltaSeconds, Error))
		{
			return;
		}
	}
	catch (const std::exception& Exception)
	{
		Error = Exception.what();
	}
	ProjectScript.reset();
	Engine_Log_Error("Game script stopped: %s", Error.c_str());
}

#if EDITOR_ENGINE
bool CWorld::LoadProjectStarter(std::string& Error)
{
	return PopulateLevel(CLevel::MakeProjectStarter(), {}, Error);
}

bool CWorld::CapturePlayLevel(CLevel& Snapshot, std::string& Error) const
{
	return CaptureLevel(Snapshot, Error);
}

bool CWorld::LoadPlayLevel(CLevel&& Snapshot, std::string& Error, const std::filesystem::path& SourcePath)
{
	if (!PopulateLevel(std::move(Snapshot), SourcePath, Error))
	{
		return false;
	}
	for (auto* Actor : ActorObjects)
	{
		if (const auto* Light = dynamic_cast<const GLight*>(Actor))
		{
			auto* Component = const_cast<CLightComponent*>(Light->GetLightComponent());
			if (auto* Glyph = Component ? Component->GetLightMesh() : nullptr)
			{
				Glyph->SetVisible(false);
			}
		}
	}
	return true;
}

bool CWorld::LoadEditingSnapshot(CLevel&& Snapshot, const CWorld& Previous, std::string& Error)
{
	if (!PopulateLevel(std::move(Snapshot), Previous.LevelPath, Error))
	{
		return false;
	}
	SavedSceneState = Previous.SavedSceneState;
	// Discarded redo records must not make old persistent IDs available for another Actor.
	NextActorId = (std::max)(NextActorId, Previous.NextActorId);
	return true;
}

GActorObject* CWorld::PlaceActor(EPlaceableActorType Type, const DirectX::XMFLOAT3& Position, std::string& Error)
{
	const auto SavedActorCount = std::count_if(ActorObjects.begin(), ActorObjects.end(), [](GActorObject* Object)
		{ return Object && Object->IsLevelActor() && !dynamic_cast<GCamera*>(Object) && !Object->IsPeriodOfDestruction(); });
	if (static_cast<size_t>(SavedActorCount) >= CLevel::MaximumActorCount)
	{
		Error = "A Level can contain at most 2048 actors.";
		return nullptr;
	}
	if (NextActorId >= CLevel::FirstRuntimeActorId)
	{
		Error = "The Level has no more persistent Actor IDs.";
		return nullptr;
	}
	GActorObject* Actor = nullptr;
	const char* Label = nullptr;
	XMFLOAT3 ActorPosition = Position;
	switch (Type)
	{
	case EPlaceableActorType::Actor:
		Actor = CreateActorObject<GActorObject>();
		Label = "Actor";
		break;
	case EPlaceableActorType::StaticMesh:
	case EPlaceableActorType::Cube:
	case EPlaceableActorType::Sphere:
	case EPlaceableActorType::Cylinder:
	case EPlaceableActorType::Cone:
	case EPlaceableActorType::Plane:
	{
		const bool bDefaultStaticMesh = Type == EPlaceableActorType::StaticMesh;
		const auto PrimitiveType = bDefaultStaticMesh ? EPlaceableActorType::Cube : Type;
		float PlacementHeight = 0.f;
		Actor = CLevel::CreateStaticMeshPrimitive(*this, PrimitiveType, PlacementHeight);
		Label = bDefaultStaticMesh ? "Static Mesh" : CLevel::GetStaticMeshPrimitiveLabel(PrimitiveType);
		ActorPosition.y += PlacementHeight;
		break;
	}
	case EPlaceableActorType::Pawn:
	{
		auto* Pawn = CreateActorObject<GPawn>();
		Pawn->CreateMesh(2.f, 1.3f, 1.3f);
		if (!Pawn->GetMeshSource().bInitialized || Pawn->GetMaterials()->empty())
		{
			break;
		}
		Pawn->GetMaterials()->front()->SetBaseColor(fvector_4d(.12f, .38f, .85f, 1.f));
		Pawn->bAutoPossess = std::none_of(ActorObjects.begin(), ActorObjects.end(), [](GActorObject* Object)
		{
			const auto* Other = dynamic_cast<GPawn*>(Object);
			return Other && Other->IsAutoPossessed();
		});
		Actor = Pawn;
		Label = "Pawn";
		ActorPosition.y += 1.f;
		break;
	}
	case EPlaceableActorType::Camera:
	{
		auto* SceneCamera = CreateActorObject<GCameraActor>();
		SceneCamera->GetRootComponent()->SetRotationBasis(
			Camera->GetRightVector(), Camera->GetUPVector(), Camera->GetForwardVector());
		SceneCamera->bStartupCamera = std::none_of(ActorObjects.begin(), ActorObjects.end(), [](GActorObject* Object)
		{
			const auto* Other = dynamic_cast<GCameraActor*>(Object);
			return Other && Other->IsStartupCamera();
		});
		Actor = SceneCamera;
		Label = "Camera";
		ActorPosition.y += 3.f;
		break;
	}
	case EPlaceableActorType::DirectionalLight:
	{
		auto* Light = CreateActorObject<GParallelLight>();
		Light->SetRotation(fvector_3d(45.f, -35.f, 0.f));
		Actor = Light;
		Label = "Directional Light";
		ActorPosition.y += 3.f;
		break;
	}
	case EPlaceableActorType::PointLight:
	{
		auto* Light = CreateActorObject<GPointLight>();
		Light->SetAnimatePosition(false);
		Light->SetLightIntensity(fvector_3d(2.f));
		Actor = Light;
		Label = "Point Light";
		ActorPosition.y += 2.f;
		break;
	}
	case EPlaceableActorType::SpotLight:
	{
		auto* Light = CreateActorObject<GSpotLight>();
		Light->SetRotation(fvector_3d(55.f, 0.f, 0.f));
		Light->SetLightIntensity(fvector_3d(3.f));
		Actor = Light;
		Label = "Spot Light";
		ActorPosition.y += 3.f;
		break;
	}
	case EPlaceableActorType::RectLight:
	{
		auto* Light = CreateActorObject<GRectLight>();
		Light->SetRotation(fvector_3d(55.f, 0.f, 0.f));
		Light->SetEndAttenuation(15.f);
		Light->SetLightIntensity(fvector_3d(5.f));
		Actor = Light;
		Label = "Rect Light";
		ActorPosition.y += 3.f;
		break;
	}
	case EPlaceableActorType::SkySphere:
	{
		const bool bHasSky = std::any_of(ActorObjects.begin(), ActorObjects.end(), [](GActorObject* Object)
		{
			const auto* Sky = dynamic_cast<GSky*>(Object);
			return Sky && Sky->IsLevelActor() && !Sky->IsPeriodOfDestruction();
		});
		if (bHasSky)
		{
			Error = "This Level already has a Sky Sphere. Select it in OutLine, or delete it before placing another.";
			return nullptr;
		}
		Actor = CreateActorObject<GSky>();
		Label = "Sky Sphere";
		ActorPosition = {0.f, 0.f, 0.f};
		break;
	}
	case EPlaceableActorType::TriggerVolume:
		Actor = CreateActorObject<GTriggerVolume>();
		Label = "Trigger Volume";
		ActorPosition.y += Actor->GetBoxCollision().HalfExtents.y;
		break;
	}
	if (!Actor)
	{
		Error = "Could not create the placed actor.";
		return nullptr;
	}
	std::string Name = Label;
	for (size_t Suffix = 2; std::any_of(ActorObjects.begin(), ActorObjects.end(), [&](GActorObject* Object)
		{ return Object != Actor && Object->GetName() == Name; }); ++Suffix)
	{
		Name = std::string(Label) + " " + std::to_string(Suffix);
	}
	Actor->Rename(Name);
	Actor->SetPosition(ActorPosition);
	return Actor;
}

void CWorld::SetLevelInputEnabled(bool bEnabled)
{
	if (bEnabled)
	{
		for (auto* Input : SuspendedInputs)
		{
			Input->OnInitialize();
		}
		SuspendedInputs.clear();
		return;
	}
	const auto Objects = CollectLevelObjects();
	SuspendedInputs.reserve(Objects.size());
	for (auto* Object : Objects)
	{
		if (auto* Input = dynamic_cast<CInputComponent*>(Object); Input && Input->HasViewportBindings())
		{
			SuspendedInputs.push_back(Input);
			Input->OnShutdown();
		}
	}
}
#endif

void CWorld::ShutdownLevelObjects()
{
	bGameplayStarted = false;
	bRestartRequested = false;
	bGameplayPaused = false;
	GameplayLevelRequest.clear();
	const auto Objects = CollectLevelObjects();
	for (auto It = Objects.rbegin(); It != Objects.rend(); ++It)
	{
		try
		{
			(*It)->OnShutdown();
		}
		catch (const std::exception& Exception)
		{
			Engine_Log_Error("Level object shutdown failed: %s", Exception.what());
		}
	}
	bLevelObjectsInitialized = false;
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
#if EDITOR_ENGINE
	if (!FGameProject::IsProjectLevel(Path, false))
	{
		Error = "Save the Level inside the active project's Content folder.";
		return false;
	}
#endif
	CLevel Snapshot;
	if (!CaptureLevel(Snapshot, Error))
	{
		return false;
	}
	auto& Settings = Snapshot.Settings;
	if (!Settings.IndoorBouncePath.empty())
	{
		const auto Absolute = std::filesystem::path(FEnginePathHelper::GetProjectRootPath()) / Settings.IndoorBouncePath;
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
#if EDITOR_ENGINE
	if (!FGameProject::IsProjectLevel(Path, true))
	{
		Error = "Open a Level inside the active project's Content folder.";
		return false;
	}
#endif
	if (!ActorObjects.empty() || !LevelPath.empty())
	{
		Error = "Open the Level in a fresh world.";
		return false;
	}
	CLevel LoadedLevel;
	return LoadedLevel.Load(Path, Error) && PopulateLevel(std::move(LoadedLevel), Path, Error);
}

bool CWorld::PopulateLevel(CLevel&& LoadedLevel, const std::filesystem::path& Path, std::string& Error)
{
	if (!ActorObjects.empty() || !LevelPath.empty())
	{
		Error = "Open the Level in a fresh world.";
		return false;
	}
	if (!LoadedLevel.Populate(*this, Error))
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
