#include "ProjectScript.h"
#include "Camera.h"
#include "World.h"
#include "../Actor/CameraActor.h"
#include "../Actor/Core/ActorObject.h"
#include "../Actor/Pawn.h"
#include "../GameplayFramework/PlayerController.h"
#include "../GameplayFramework/ProjectGameServices.h"
#include "Core/Path/EnginePath.h"

#define USE_EDGEMODE_JSRT
#include <jsrt.h>
#undef USE_EDGEMODE_JSRT

#include <atomic>
#include <climits>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <limits>
#include <string_view>

namespace
{
	// Resolve the Windows SDK's Edge-mode API from the system DLL only when a project uses scripts.
#define GY_SCRIPT_API(Function) \
	Function(JsCreateRuntime) Function(JsDisposeRuntime) Function(JsCreateContext) \
	Function(JsGetCurrentContext) Function(JsSetCurrentContext) Function(JsGetGlobalObject) \
	Function(JsCreateObject) Function(JsCreateFunction) Function(JsGetPropertyIdFromName) \
	Function(JsSetProperty) Function(JsGetProperty) Function(JsGetValueType) Function(JsAddRef) \
	Function(JsGetUndefinedValue) Function(JsGetNullValue) Function(JsBoolToBoolean) \
	Function(JsBooleanToBool) Function(JsNumberToDouble) \
	Function(JsDoubleToNumber) Function(JsPointerToString) Function(JsStringToPointer) \
	Function(JsCreateTypeError) Function(JsSetException) Function(JsGetAndClearException) \
	Function(JsRunScript) Function(JsCallFunction) Function(JsDisableRuntimeExecution) \
	Function(JsEnableRuntimeExecution)

	struct FScriptApi
	{
		HMODULE Module = nullptr;
#define GY_DECLARE_SCRIPT_API(Name) decltype(&::Name) Name = nullptr;
		GY_SCRIPT_API(GY_DECLARE_SCRIPT_API)
#undef GY_DECLARE_SCRIPT_API

		~FScriptApi()
		{
			if (Module)
			{
				FreeLibrary(Module);
			}
		}

		bool Load()
		{
			Module = LoadLibraryExW(L"chakra.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
			if (!Module)
			{
				return false;
			}
#define GY_LOAD_SCRIPT_API(Name) Name = reinterpret_cast<decltype(Name)>(GetProcAddress(Module, #Name)); if (!Name) { return false; }
			GY_SCRIPT_API(GY_LOAD_SCRIPT_API)
#undef GY_LOAD_SCRIPT_API
			return true;
		}
	};
#undef GY_SCRIPT_API

	class FScriptContextScope
	{
	public:
		FScriptContextScope(const FScriptApi& InApi, JsContextRef Context) : Api(InApi)
		{
			bActive = Api.JsGetCurrentContext(&Previous) == JsNoError && Api.JsSetCurrentContext(Context) == JsNoError;
		}

		~FScriptContextScope()
		{
			if (bActive)
			{
				Api.JsSetCurrentContext(Previous);
			}
		}

		explicit operator bool() const { return bActive; }

	private:
		const FScriptApi& Api;
		JsContextRef Previous = JS_INVALID_REFERENCE;
		bool bActive = false;
	};

	bool ReadScript(const std::filesystem::path& Path, std::wstring& Script)
	{
		constexpr std::streamoff MaximumScriptBytes = 4 * 1024 * 1024;
		std::ifstream Input(Path, std::ios::binary | std::ios::ate);
		const auto Size = Input.tellg();
		if (Size <= 0 || Size > MaximumScriptBytes)
		{
			return false;
		}
		std::string Content(static_cast<size_t>(Size), '\0');
		Input.seekg(0);
		if (!Input.read(Content.data(), static_cast<std::streamsize>(Size)) || Content.find('\0') != std::string::npos)
		{
			return false;
		}
		const int Bytes = static_cast<int>(Size);
		const int Characters = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, Content.data(), Bytes, nullptr, 0);
		if (Characters <= 0)
		{
			return false;
		}
		Script.resize(Characters);
		return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, Content.data(), Bytes, Script.data(), Characters) == Characters;
	}

	std::string ToUtf8(std::wstring_view Text)
	{
		if (Text.empty() || Text.size() > INT_MAX)
		{
			return {};
		}
		const auto Count = static_cast<int>(Text.size());
		const int Size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, Text.data(), Count, nullptr, 0, nullptr, nullptr);
		if (Size <= 0)
		{
			return {};
		}
		std::string Result(Size, '\0');
		if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, Text.data(), Count, Result.data(), Size, nullptr, nullptr) != Size)
		{
			return {};
		}
		return Result;
	}
}

struct FProjectScript::FState
{
	FState(CWorld& InWorld, const std::filesystem::path& Path) : World(InWorld), ScriptName(Path.u8string()) {}

	~FState()
	{
		if (Deadline)
		{
			SetThreadpoolTimer(Deadline, nullptr, 0, 0);
			WaitForThreadpoolTimerCallbacks(Deadline, TRUE);
			CloseThreadpoolTimer(Deadline);
		}
		if (Runtime != JS_INVALID_RUNTIME_HANDLE)
		{
			Api.JsDisposeRuntime(Runtime);
		}
	}

	bool Initialize(const std::filesystem::path& Path, std::string& Error)
	{
		std::wstring Source;
		if (!ReadScript(Path, Source))
		{
			Error = "Could not read a nonempty UTF-8 game script (maximum 4 MiB): " + ScriptName;
			return false;
		}
		if (!Api.Load())
		{
			Error = "The Windows Chakra JavaScript runtime is unavailable.";
			return false;
		}
		const auto Flags = static_cast<JsRuntimeAttributes>(JsRuntimeAttributeDisableBackgroundWork |
			JsRuntimeAttributeAllowScriptInterrupt | JsRuntimeAttributeDisableEval | JsRuntimeAttributeDisableFatalOnOOM);
		if (Api.JsCreateRuntime(Flags, nullptr, &Runtime) != JsNoError ||
			Api.JsCreateContext(Runtime, &Context) != JsNoError ||
			!(Deadline = CreateThreadpoolTimer(&OnDeadline, this, nullptr)))
		{
			Error = "Could not initialize the game script runtime.";
			return false;
		}
		FScriptContextScope Scope(Api, Context);
		JsValueRef Global = JS_INVALID_REFERENCE;
		JsValueRef EngineObject = JS_INVALID_REFERENCE;
		if (!Scope || Api.JsGetGlobalObject(&Global) != JsNoError || Api.JsCreateObject(&EngineObject) != JsNoError ||
			!BindFunction(EngineObject, L"registerGame", &RegisterGame) ||
			!BindFunction(EngineObject, L"setActorRotation", &SetActorRotation) ||
			!BindFunction(EngineObject, L"findActorId", &FindActorId) ||
			!BindFunction(EngineObject, L"getActorTransform", &GetActorTransform) ||
			!BindFunction(EngineObject, L"setActorPosition", &SetActorVector<EActorVector::Position>) ||
			!BindFunction(EngineObject, L"setActorRotationById", &SetActorVector<EActorVector::Rotation>) ||
			!BindFunction(EngineObject, L"setActorScale", &SetActorVector<EActorVector::Scale>) ||
			!BindFunction(EngineObject, L"setActorVisible", &SetActorVisible) ||
			!BindFunction(EngineObject, L"spawnActor", &SpawnActor) ||
			!BindFunction(EngineObject, L"destroyActor", &DestroyActor) ||
			!BindFunction(EngineObject, L"possessPawn", &PossessPawn) ||
			!BindFunction(EngineObject, L"unpossessPawn", &UnpossessPawn) ||
			!BindFunction(EngineObject, L"getControlledPawnName", &GetControlledPawnName) ||
			!BindFunction(EngineObject, L"movePlayer", &MovePlayer) ||
			!BindFunction(EngineObject, L"setPlayerRotation", &SetPlayerRotation) ||
			!BindFunction(EngineObject, L"getPlayerMoveInput", &GetPlayerMoveInput) ||
			!BindFunction(EngineObject, L"setDefaultPlayerMovementEnabled", &SetDefaultPlayerMovementEnabled) ||
			!BindFunction(EngineObject, L"setPlayerCamera", &SetPlayerCamera) ||
			!BindFunction(EngineObject, L"setPlayerCameraById", &SetPlayerCameraById) ||
			!BindFunction(EngineObject, L"getGameplayCameraPosition", &GetGameplayCameraPosition) ||
			!BindFunction(EngineObject, L"getPlayerPosition", &GetPlayerPosition) ||
			!BindFunction(EngineObject, L"isRunnerGrounded", &IsRunnerGrounded) ||
			!BindFunction(EngineObject, L"jumpRunner", &JumpRunner) ||
			!BindFunction(EngineObject, L"resetRunner", &ResetRunner) ||
			!BindFunction(EngineObject, L"setRunnerPaused", &SetRunnerPaused) ||
			!BindFunction(EngineObject, L"hasEnteredTrigger", &HasEnteredTrigger) ||
			!BindFunction(EngineObject, L"hasExitedTrigger", &HasExitedTrigger) ||
			!BindFunction(EngineObject, L"isOverlappingTrigger", &IsOverlappingTrigger) ||
			!BindFunction(EngineObject, L"getInputAction", &GetInputAction) ||
			!BindFunction(EngineObject, L"setHudText", &SetHudText) ||
			!BindFunction(EngineObject, L"setHudProgress", &SetHudProgress) ||
			!BindFunction(EngineObject, L"removeHudElement", &RemoveHudElement) ||
			!BindFunction(EngineObject, L"clearHud", &ClearHud) ||
			!BindFunction(EngineObject, L"restartLevel", &RestartLevel) ||
			!BindFunction(EngineObject, L"loadLevel", &LoadLevel) ||
			!BindFunction(EngineObject, L"getCurrentLevel", &GetCurrentLevel) ||
			!BindFunction(EngineObject, L"setGamePaused", &SetGamePaused) ||
			!BindFunction(EngineObject, L"isGamePaused", &IsGamePaused) ||
			!BindFunction(EngineObject, L"setHudButton", &SetHudButton) ||
			!BindFunction(EngineObject, L"wasHudButtonPressed", &WasHudButtonPressed) ||
			!BindFunction(EngineObject, L"playSound", &PlaySoundEffect) ||
			!BindFunction(EngineObject, L"setSoundVolume", &SetSoundVolume) ||
			!BindFunction(EngineObject, L"writeSave", &WriteData<false>) ||
			!BindFunction(EngineObject, L"readSave", &ReadData<false>) ||
			!BindFunction(EngineObject, L"writeSetting", &WriteData<true>) ||
			!BindFunction(EngineObject, L"readSetting", &ReadData<true>) ||
			!SetProperty(Global, L"GYEngine", EngineObject))
		{
			Error = "Could not bind the game script API.";
			return false;
		}

		bAcceptRegistration = true;
		const JsErrorCode RunResult = RunTimed([&]
		{
			JsValueRef Result = JS_INVALID_REFERENCE;
			return Api.JsRunScript(Source.c_str(), 0, Path.c_str(), &Result);
		});
		bAcceptRegistration = false;
		if (!CheckResult(RunResult, "script load", Error))
		{
			return false;
		}
		if (Game == JS_INVALID_REFERENCE)
		{
			Error = ScriptName + ": call GYEngine.registerGame once in the startup script.";
			return false;
		}
		return CheckResult(RunTimed([&]
		{
			auto Result = GetCallback(L"beginPlay", BeginPlay);
			if (Result == JsNoError) { Result = GetCallback(L"tick", Tick); }
			if (Result == JsNoError) { Result = GetCallback(L"onTriggerEnter", TriggerEnter); }
			if (Result == JsNoError) { Result = GetCallback(L"onTriggerExit", TriggerExit); }
			return Result;
		}), "register callbacks", Error) && Call(BeginPlay, nullptr, "beginPlay", Error);
	}

	bool Advance(float DeltaSeconds, std::string& Error)
	{
		Audio.Update();
		if (Tick == JS_INVALID_REFERENCE && TriggerEnter == JS_INVALID_REFERENCE && TriggerExit == JS_INVALID_REFERENCE)
		{
			return true;
		}
		FScriptContextScope Scope(Api, Context);
		JsValueRef Delta = JS_INVALID_REFERENCE;
		if (!Scope)
		{
			Error = ScriptName + ": could not activate the gameplay script context.";
			return false;
		}
		const bool bPaused = World.IsGameplayPaused();
		if (!bPaused && !DispatchTriggerEvents(Error))
		{
			return false;
		}
		if (Tick == JS_INVALID_REFERENCE)
		{
			return true;
		}
		if (Api.JsDoubleToNumber(bPaused || World.IsGameplayPaused() ? 0.f : DeltaSeconds, &Delta) != JsNoError)
		{
			Error = ScriptName + ": could not prepare the tick callback.";
			return false;
		}
		return Call(Tick, Delta, "tick", Error);
	}

	bool DispatchTriggerEvents(std::string& Error)
	{
		const auto& PendingEvents = World.GetPlayerController().GetTriggerEvents();
		if (PendingEvents.empty() || (TriggerEnter == JS_INVALID_REFERENCE && TriggerExit == JS_INVALID_REFERENCE))
		{
			return true;
		}
		// A callback can change possession, which clears the controller's events.
		const auto Events = PendingEvents;
		return CheckResult(RunTimed([&]
		{
			for (const auto& Event : Events)
			{
				const auto Function = Event.Type == ETriggerEvent::Enter ? TriggerEnter : TriggerExit;
				if (Function == JS_INVALID_REFERENCE)
				{
					continue;
				}
				const auto Name = MakeString(Event.Name);
				if (Name == JS_INVALID_REFERENCE)
				{
					return JsErrorInvalidArgument;
				}
				JsValueRef Arguments[]{Game, Name};
				const auto Result = Api.JsCallFunction(Function, Arguments, 2, nullptr);
				if (Result != JsNoError)
				{
					return Result;
				}
			}
			return JsNoError;
		}), "trigger event", Error);
	}

	static void CALLBACK OnDeadline(PTP_CALLBACK_INSTANCE, void* State, PTP_TIMER)
	{
		auto& Self = *static_cast<FState*>(State);
		Self.bTimedOut = Self.Api.JsDisableRuntimeExecution(Self.Runtime) == JsNoError;
	}

	template<class FCall>
	JsErrorCode RunTimed(FCall&& Operation)
	{
		constexpr LONGLONG TimeoutTicks = -10'000'000; // One second in Windows relative 100 ns ticks.
		const auto Bits = static_cast<ULONGLONG>(TimeoutTicks);
		FILETIME Due{static_cast<DWORD>(Bits), static_cast<DWORD>(Bits >> 32)};
		bTimedOut = false;
		SetThreadpoolTimer(Deadline, &Due, 0, 0);
		const auto Result = Operation();
		SetThreadpoolTimer(Deadline, nullptr, 0, 0);
		WaitForThreadpoolTimerCallbacks(Deadline, TRUE);
		if (bTimedOut)
		{
			Api.JsEnableRuntimeExecution(Runtime);
			return JsErrorScriptTerminated;
		}
		return Result;
	}

	bool CheckResult(JsErrorCode Result, const char* Phase, std::string& Error)
	{
		if (Result == JsNoError)
		{
			return true;
		}
		Error = ScriptName + " (" + Phase + "): ";
		if (Result == JsErrorScriptTerminated)
		{
			Error += "JavaScript exceeded the execution time limit.";
			return false;
		}

		JsValueRef Exception = JS_INVALID_REFERENCE;
		std::string Detail;
		if (Api.JsGetAndClearException(&Exception) == JsNoError && Exception != JS_INVALID_REFERENCE)
		{
			const auto ExtractResult = RunTimed([&]
			{
				JsValueRef Text = JS_INVALID_REFERENCE;
				if (GetProperty(Exception, L"stack", Text) == JsNoError)
				{
					Detail = GetString(Text);
				}
				if (Detail.empty() && GetProperty(Exception, L"message", Text) == JsNoError)
				{
					Detail = GetString(Text);
				}
				return JsNoError;
			});
			if (Detail.empty() && ExtractResult == JsNoError)
			{
				Detail = GetString(Exception);
			}
		}
		Error += Detail.empty() ? "JavaScript runtime error " + std::to_string(Result) + "." : Detail;
		return false;
	}

	bool Call(JsValueRef Function, JsValueRef Argument, const char* Phase, std::string& Error)
	{
		if (Function == JS_INVALID_REFERENCE)
		{
			return true;
		}
		return CheckResult(RunTimed([&]
		{
			JsValueRef Arguments[]{Game, Argument};
			return Api.JsCallFunction(Function, Arguments, Argument ? 2 : 1, nullptr);
		}), Phase, Error);
	}

	JsErrorCode GetProperty(JsValueRef Object, const wchar_t* Name, JsValueRef& Value) const
	{
		JsPropertyIdRef Id = JS_INVALID_REFERENCE;
		const auto Status = Api.JsGetPropertyIdFromName(Name, &Id);
		return Status == JsNoError ? Api.JsGetProperty(Object, Id, &Value) : Status;
	}

	bool SetProperty(JsValueRef Object, const wchar_t* Name, JsValueRef Value) const
	{
		JsPropertyIdRef Id = JS_INVALID_REFERENCE;
		return Api.JsGetPropertyIdFromName(Name, &Id) == JsNoError && Api.JsSetProperty(Object, Id, Value, true) == JsNoError;
	}

	bool BindFunction(JsValueRef Object, const wchar_t* Name, JsNativeFunction Callback)
	{
		JsValueRef Function = JS_INVALID_REFERENCE;
		return Api.JsCreateFunction(Callback, this, &Function) == JsNoError && SetProperty(Object, Name, Function);
	}

	JsErrorCode GetCallback(const wchar_t* Name, JsValueRef& Function) const
	{
		JsValueRef Value = JS_INVALID_REFERENCE;
		auto Result = GetProperty(Game, Name, Value);
		if (Result != JsNoError)
		{
			return Result;
		}
		JsValueType Type{};
		Result = Api.JsGetValueType(Value, &Type);
		if (Result != JsNoError || Type == JsUndefined)
		{
			return Result;
		}
		if (Type != JsFunction)
		{
			Raise(L"Game callbacks must be functions when supplied.");
			return JsErrorScriptException;
		}
		Result = Api.JsAddRef(Value, nullptr);
		if (Result == JsNoError)
		{
			Function = Value;
		}
		return Result;
	}

	void Raise(std::wstring_view Message) const
	{
		JsValueRef Text = JS_INVALID_REFERENCE;
		JsValueRef Exception = JS_INVALID_REFERENCE;
		if (Api.JsPointerToString(Message.data(), Message.size(), &Text) == JsNoError &&
			Api.JsCreateTypeError(Text, &Exception) == JsNoError)
		{
			Api.JsSetException(Exception);
		}
	}

	std::string GetString(JsValueRef Value) const
	{
		const wchar_t* Text = nullptr;
		size_t Count = 0;
		return Api.JsStringToPointer(Value, &Text, &Count) == JsNoError ? ToUtf8({Text, Count}) : std::string{};
	}

	JsValueRef MakeString(std::string_view Text) const
	{
		if (Text.empty())
		{
			JsValueRef Result = JS_INVALID_REFERENCE;
			Api.JsPointerToString(L"", 0, &Result);
			return Result;
		}
		if (Text.size() > INT_MAX)
		{
			return JS_INVALID_REFERENCE;
		}
		const auto Bytes = static_cast<int>(Text.size());
		const int Characters = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, Text.data(), Bytes, nullptr, 0);
		if (Characters <= 0)
		{
			return JS_INVALID_REFERENCE;
		}
		std::wstring Value(Characters, L'\0');
		JsValueRef Result = JS_INVALID_REFERENCE;
		if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, Text.data(), Bytes, Value.data(), Characters) == Characters)
		{
			Api.JsPointerToString(Value.data(), Value.size(), &Result);
		}
		return Result;
	}

	JsValueRef MakeBoolean(bool bValue) const
	{
		JsValueRef Result = JS_INVALID_REFERENCE;
		Api.JsBoolToBoolean(bValue, &Result);
		return Result;
	}

	JsValueRef GetUndefined() const
	{
		JsValueRef Result = JS_INVALID_REFERENCE;
		Api.JsGetUndefinedValue(&Result);
		return Result;
	}

	JsValueRef GetNull() const
	{
		JsValueRef Result = JS_INVALID_REFERENCE;
		Api.JsGetNullValue(&Result);
		return Result;
	}

	JsValueRef MakeVector(float X, float Y, float Z) const
	{
		JsValueRef Object = JS_INVALID_REFERENCE;
		if (Api.JsCreateObject(&Object) != JsNoError)
		{
			return JS_INVALID_REFERENCE;
		}
		const wchar_t* Names[] = { L"x", L"y", L"z" };
		const float Values[] = { X, Y, Z };
		for (size_t Index = 0; Index < std::size(Values); ++Index)
		{
			JsValueRef Value = JS_INVALID_REFERENCE;
			if (Api.JsDoubleToNumber(Values[Index], &Value) != JsNoError || !SetProperty(Object, Names[Index], Value))
			{
				return JS_INVALID_REFERENCE;
			}
		}
		return Object;
	}

	template<size_t Count>
	bool ReadNumbers(const JsValueRef* Arguments, double (&Values)[Count]) const
	{
		for (size_t Index = 0; Index < Count; ++Index)
		{
			if (Api.JsNumberToDouble(Arguments[Index], &Values[Index]) != JsNoError || !std::isfinite(Values[Index]))
			{
				return false;
			}
		}
		return true;
	}

	static float WrapDegrees(double Degrees)
	{
		return static_cast<float>(std::fmod(Degrees, 360.0));
	}

	template<class FCall>
	JsValueRef CallEngineFunction(bool bConstruct, unsigned short ArgumentCount, unsigned short ExpectedCount,
		std::wstring_view SignatureError, FCall&& Call)
	{
		try
		{
			// Chakra includes the receiver as argument zero.
			if (!bConstruct && ArgumentCount == ExpectedCount + 1)
			{
				return Call();
			}
			Raise(SignatureError);
		}
		catch (...)
		{
			Raise(L"Could not execute the engine script function.");
		}
		return JS_INVALID_REFERENCE;
	}

	static JsValueRef CALLBACK RegisterGame(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		JsValueType Type{};
		if (bConstruct || ArgumentCount != 2 || !Self.bAcceptRegistration || Self.Game != JS_INVALID_REFERENCE ||
			Self.Api.JsGetValueType(Arguments[1], &Type) != JsNoError || Type != JsObject)
		{
			Self.Raise(L"Call GYEngine.registerGame once during startup with a game object.");
			return JS_INVALID_REFERENCE;
		}
		if (Self.Api.JsAddRef(Arguments[1], nullptr) != JsNoError)
		{
			Self.Raise(L"Could not retain the registered game object.");
			return JS_INVALID_REFERENCE;
		}
		Self.Game = Arguments[1];
		return Self.GetUndefined();
	}

	static JsValueRef CALLBACK SetActorRotation(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		constexpr auto SignatureError = L"Expected an actor name and three finite rotation angles.";
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 4, SignatureError, [&]
		{
			const auto Name = Self.GetString(Arguments[1]);
			double Angles[3];
			if (Name.empty() || !Self.ReadNumbers(Arguments + 2, Angles))
			{
				Self.Raise(SignatureError);
				return JS_INVALID_REFERENCE;
			}
			if (auto* Target = Self.World.FindUniqueLevelActor(Name))
			{
				Self.SetRotation(*Target, Angles[0], Angles[1], Angles[2]);
				return Self.MakeBoolean(true);
			}
			return Self.MakeBoolean(false);
		});
	}

	void SetRotation(GActorObject& Target, double Pitch, double Yaw, double Roll)
	{
		Target.SetRotation(frotator(WrapDegrees(Pitch), WrapDegrees(Yaw), WrapDegrees(Roll)));
		RefreshFixedCamera(Target);
	}

	void RefreshFixedCamera(GActorObject& Target)
	{
		auto& Player = World.GetPlayerController();
		if (auto* Camera = dynamic_cast<GCameraActor*>(&Target);
			Camera && Player.IsActiveCamera(*Camera) &&
			(!Camera->GetFollowSettings().bEnabled || !Player.GetControlledPawn()))
		{
			World.GetCamera()->SetGameplayView(*Camera);
		}
	}

	std::uint64_t ReadActorId(JsValueRef Value) const
	{
		const auto Text = GetString(Value);
		std::uint64_t Id = 0;
		const auto Parsed = std::from_chars(Text.data(), Text.data() + Text.size(), Id);
		return Parsed.ec == std::errc{} && Parsed.ptr == Text.data() + Text.size() ? Id : 0;
	}

	static JsValueRef CALLBACK FindActorId(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 1, L"findActorId expects an Actor name.", [&]
		{
			const auto* Actor = Self.World.FindUniqueLevelActor(Self.GetString(Arguments[1]));
			return Actor ? Self.MakeString(std::to_string(Actor->GetActorId())) : Self.GetNull();
		});
	}

	static JsValueRef CALLBACK GetActorTransform(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 1, L"getActorTransform expects an Actor ID.", [&]
		{
			const auto* Actor = Self.World.FindLevelActorById(Self.ReadActorId(Arguments[1]));
			if (!Actor)
			{
				return Self.GetNull();
			}
			const auto& Position = Actor->GetPosition();
			const auto Rotation = Actor->GetRotation();
			const auto Scale = Actor->GetScale();
			JsValueRef Object = JS_INVALID_REFERENCE;
			if (Self.Api.JsCreateObject(&Object) != JsNoError ||
				!Self.SetProperty(Object, L"position", Self.MakeVector(Position.x, Position.y, Position.z)) ||
				!Self.SetProperty(Object, L"rotation", Self.MakeVector(Rotation.pitch, Rotation.yaw, Rotation.roll)) ||
				!Self.SetProperty(Object, L"scale", Self.MakeVector(Scale.x, Scale.y, Scale.z)) ||
				!Self.SetProperty(Object, L"visible", Self.MakeBoolean(Actor->IsVisible())))
			{
				return JS_INVALID_REFERENCE;
			}
			return Object;
		});
	}

	enum class EActorVector { Position, Rotation, Scale };

	template<EActorVector Property>
	static JsValueRef CALLBACK SetActorVector(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		constexpr auto Signature = L"Expected an Actor ID and three finite transform values.";
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 4, Signature, [&]
		{
			float Values[3];
			if (!Self.ReadHudNumbers(Arguments + 2, Values))
			{
				Self.Raise(Signature);
				return JS_INVALID_REFERENCE;
			}
			auto* Actor = Self.World.FindLevelActorById(Self.ReadActorId(Arguments[1]));
			if (!Actor)
			{
				return Self.MakeBoolean(false);
			}
			if constexpr (Property == EActorVector::Position)
			{
				Actor->SetPosition({Values[0], Values[1], Values[2]});
				Self.RefreshFixedCamera(*Actor);
			}
			else if constexpr (Property == EActorVector::Rotation)
			{
				Self.SetRotation(*Actor, Values[0], Values[1], Values[2]);
			}
			else
			{
				Actor->SetScale(fvector_3d(Values[0], Values[1], Values[2]));
			}
			return Self.MakeBoolean(true);
		});
	}

	static JsValueRef CALLBACK SetActorVisible(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		constexpr auto Signature = L"setActorVisible expects an Actor ID and a boolean.";
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 2, Signature, [&]
		{
			bool bVisible = false;
			if (Self.Api.JsBooleanToBool(Arguments[2], &bVisible) != JsNoError)
			{
				Self.Raise(Signature);
				return JS_INVALID_REFERENCE;
			}
			auto* Actor = Self.World.FindLevelActorById(Self.ReadActorId(Arguments[1]));
			if (Actor) { Actor->SetVisible(bVisible); }
			return Self.MakeBoolean(Actor != nullptr);
		});
	}

	static JsValueRef CALLBACK SpawnActor(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 1, L"spawnActor expects an Actor name.", [&]
		{
			const auto* Actor = Self.World.SpawnRuntimeActor(Self.GetString(Arguments[1]));
			return Actor ? Self.MakeString(std::to_string(Actor->GetActorId())) : Self.GetNull();
		});
	}

	static JsValueRef CALLBACK DestroyActor(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 1, L"destroyActor expects an Actor ID.", [&]
		{
			return Self.MakeBoolean(Self.World.DestroyRuntimeActor(Self.ReadActorId(Arguments[1])));
		});
	}

	static JsValueRef CALLBACK PossessPawn(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		constexpr auto SignatureError = L"possessPawn expects a nonempty Pawn name.";
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 1, SignatureError, [&]
		{
			const auto Name = Self.GetString(Arguments[1]);
			if (Name.empty())
			{
				Self.Raise(SignatureError);
				return JS_INVALID_REFERENCE;
			}
			return Self.MakeBoolean(Self.World.GetPlayerController().Possess(Name));
		});
	}

	static JsValueRef CALLBACK UnpossessPawn(JsValueRef, bool bConstruct, JsValueRef*,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 0, L"unpossessPawn expects no arguments.", [&]
		{
			Self.World.GetPlayerController().Unpossess();
			return Self.GetUndefined();
		});
	}

	static JsValueRef CALLBACK GetControlledPawnName(JsValueRef, bool bConstruct, JsValueRef*,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 0, L"getControlledPawnName expects no arguments.", [&]
		{
			if (auto* Pawn = Self.World.GetPlayerController().GetControlledPawn())
			{
				return Self.MakeString(Pawn->GetName());
			}
			JsValueRef Result = JS_INVALID_REFERENCE;
			Self.Api.JsGetNullValue(&Result);
			return Result;
		});
	}

	static JsValueRef CALLBACK MovePlayer(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		constexpr auto SignatureError = L"movePlayer expects forward and right inputs in [-1, 1] and a positive delta in seconds.";
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 3, SignatureError, [&]
		{
			double Values[3];
			if (!Self.ReadNumbers(Arguments + 1, Values) || std::abs(Values[0]) > 1.0 || std::abs(Values[1]) > 1.0 ||
				Values[2] <= 0.0 || Values[2] > (std::numeric_limits<float>::max)())
			{
				Self.Raise(SignatureError);
				return JS_INVALID_REFERENCE;
			}
			const float DeltaSeconds = static_cast<float>(Values[2]);
			if (DeltaSeconds == 0.f)
			{
				Self.Raise(SignatureError);
				return JS_INVALID_REFERENCE;
			}
			return Self.MakeBoolean(Self.World.GetPlayerController().Move(
				static_cast<float>(Values[0]), static_cast<float>(Values[1]), DeltaSeconds));
		});
	}

	static JsValueRef CALLBACK SetPlayerRotation(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		constexpr auto SignatureError = L"setPlayerRotation expects three finite rotation angles in degrees.";
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 3, SignatureError, [&]
		{
			double Angles[3];
			if (!Self.ReadNumbers(Arguments + 1, Angles))
			{
				Self.Raise(SignatureError);
				return JS_INVALID_REFERENCE;
			}
			return Self.MakeBoolean(Self.World.GetPlayerController().SetRotation(
				WrapDegrees(Angles[0]), WrapDegrees(Angles[1]), WrapDegrees(Angles[2])));
		});
	}

	static JsValueRef CALLBACK GetPlayerMoveInput(JsValueRef, bool bConstruct, JsValueRef*,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 0, L"getPlayerMoveInput expects no arguments.", [&]
		{
			const auto Input = Self.World.GetPlayerController().GetMoveInput();
			JsValueRef Object = JS_INVALID_REFERENCE;
			JsValueRef Forward = JS_INVALID_REFERENCE;
			JsValueRef Right = JS_INVALID_REFERENCE;
			if (Self.Api.JsCreateObject(&Object) == JsNoError &&
				Self.Api.JsDoubleToNumber(Input.Forward, &Forward) == JsNoError &&
				Self.Api.JsDoubleToNumber(Input.Right, &Right) == JsNoError &&
				Self.SetProperty(Object, L"forward", Forward) && Self.SetProperty(Object, L"right", Right))
			{
				return Object;
			}
			return JS_INVALID_REFERENCE;
		});
	}

	static JsValueRef CALLBACK SetDefaultPlayerMovementEnabled(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		constexpr auto SignatureError = L"setDefaultPlayerMovementEnabled expects a boolean.";
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 1, SignatureError, [&]
		{
			bool bEnabled = false;
			if (Self.Api.JsBooleanToBool(Arguments[1], &bEnabled) != JsNoError)
			{
				Self.Raise(SignatureError);
				return JS_INVALID_REFERENCE;
			}
			Self.World.GetPlayerController().SetDefaultMovementEnabled(bEnabled);
			return Self.GetUndefined();
		});
	}

	static JsValueRef CALLBACK SetPlayerCamera(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		constexpr auto SignatureError = L"setPlayerCamera expects a nonempty Camera name.";
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 1, SignatureError, [&]
		{
			const auto Name = Self.GetString(Arguments[1]);
			if (Name.empty())
			{
				Self.Raise(SignatureError);
				return JS_INVALID_REFERENCE;
			}
			return Self.MakeBoolean(Self.World.GetPlayerController().SetCamera(Name));
		});
	}

	static JsValueRef CALLBACK GetPlayerPosition(JsValueRef, bool bConstruct, JsValueRef*,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 0, L"getPlayerPosition expects no arguments.", [&]
		{
			auto* Pawn = Self.World.GetPlayerController().GetControlledPawn();
			if (!Pawn)
			{
				return Self.GetNull();
			}
			const auto& Position = Pawn->GetPosition();
			return Self.MakeVector(Position.x, Position.y, Position.z);
		});
	}

	static JsValueRef CALLBACK SetPlayerCameraById(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 1, L"setPlayerCameraById expects a Camera ID.", [&]
		{
			auto* Camera = dynamic_cast<GCameraActor*>(Self.World.FindLevelActorById(Self.ReadActorId(Arguments[1])));
			return Self.MakeBoolean(Camera && Self.World.GetPlayerController().SetCamera(*Camera));
		});
	}

	static JsValueRef CALLBACK GetGameplayCameraPosition(JsValueRef, bool bConstruct, JsValueRef*,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 0, L"getGameplayCameraPosition expects no arguments.", [&]
		{
			const auto* Camera = Self.World.GetCamera();
			if (!Camera) { return Self.GetNull(); }
			const auto& Position = Camera->GetPosition();
			return Self.MakeVector(Position.x, Position.y, Position.z);
		});
	}

	static JsValueRef CALLBACK IsRunnerGrounded(JsValueRef, bool bConstruct, JsValueRef*,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 0, L"isRunnerGrounded expects no arguments.", [&]
		{
			const auto* Pawn = Self.World.GetPlayerController().GetControlledPawn();
			return Self.MakeBoolean(Pawn && Pawn->GetRunnerMovement().bEnabled && Pawn->GetRunnerMovement().IsGrounded());
		});
	}

	static JsValueRef CALLBACK JumpRunner(JsValueRef, bool bConstruct, JsValueRef*,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 0, L"jumpRunner expects no arguments.", [&]
		{
			return Self.MakeBoolean(Self.World.GetPlayerController().RequestRunnerJump());
		});
	}

	static JsValueRef CALLBACK ResetRunner(JsValueRef, bool bConstruct, JsValueRef*,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 0, L"resetRunner expects no arguments.", [&]
		{
			return Self.MakeBoolean(Self.World.GetPlayerController().ResetRunner());
		});
	}

	static JsValueRef CALLBACK SetRunnerPaused(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		constexpr auto SignatureError = L"setRunnerPaused expects a boolean.";
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 1, SignatureError, [&]
		{
			bool bPaused = false;
			if (Self.Api.JsBooleanToBool(Arguments[1], &bPaused) != JsNoError)
			{
				Self.Raise(SignatureError);
				return JS_INVALID_REFERENCE;
			}
			return Self.MakeBoolean(Self.World.GetPlayerController().SetRunnerPaused(bPaused));
		});
	}

	JsValueRef QueryTrigger(bool bConstruct, JsValueRef* Arguments, unsigned short ArgumentCount,
		std::wstring_view SignatureError, bool (FPlayerController::*Query)(std::string_view) const)
	{
		return CallEngineFunction(bConstruct, ArgumentCount, 1, SignatureError, [&]
		{
			const auto Name = GetString(Arguments[1]);
			if (Name.empty())
			{
				Raise(SignatureError);
				return JS_INVALID_REFERENCE;
			}
			return MakeBoolean((World.GetPlayerController().*Query)(Name));
		});
	}

	static JsValueRef CALLBACK HasEnteredTrigger(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		return static_cast<FState*>(State)->QueryTrigger(bConstruct, Arguments, ArgumentCount,
			L"hasEnteredTrigger expects a nonempty trigger name.", &FPlayerController::HasEnteredTrigger);
	}

	static JsValueRef CALLBACK IsOverlappingTrigger(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		return static_cast<FState*>(State)->QueryTrigger(bConstruct, Arguments, ArgumentCount,
			L"isOverlappingTrigger expects a nonempty trigger name.", &FPlayerController::IsOverlappingTrigger);
	}

	static JsValueRef CALLBACK HasExitedTrigger(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		return static_cast<FState*>(State)->QueryTrigger(bConstruct, Arguments, ArgumentCount,
			L"hasExitedTrigger expects a nonempty trigger name.", &FPlayerController::HasExitedTrigger);
	}

	static JsValueRef CALLBACK GetInputAction(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		constexpr auto SignatureError = L"getInputAction expects a nonempty action name.";
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 1, SignatureError, [&]
		{
			const auto Name = Self.GetString(Arguments[1]);
			if (Name.empty())
			{
				Self.Raise(SignatureError);
				return JS_INVALID_REFERENCE;
			}
			const auto Input = Self.World.GetInputActions().Get(Name);
			JsValueRef Object = JS_INVALID_REFERENCE;
			if (Self.Api.JsCreateObject(&Object) != JsNoError ||
				!Self.SetProperty(Object, L"down", Self.MakeBoolean(Input.bDown)) ||
				!Self.SetProperty(Object, L"pressed", Self.MakeBoolean(Input.bPressed)) ||
				!Self.SetProperty(Object, L"released", Self.MakeBoolean(Input.bReleased)))
			{
				return JS_INVALID_REFERENCE;
			}
			return Object;
		});
	}

	bool ReadHudAnchor(JsValueRef Argument, EHudAnchor& Anchor) const
	{
		const auto Name = GetString(Argument);
		const std::pair<std::string_view, EHudAnchor> Anchors[] = {
			{ "topLeft", EHudAnchor::TopLeft }, { "topRight", EHudAnchor::TopRight },
			{ "bottomLeft", EHudAnchor::BottomLeft }, { "bottomRight", EHudAnchor::BottomRight },
			{ "center", EHudAnchor::Center }
		};
		for (const auto& Entry : Anchors)
		{
			if (Entry.first == Name)
			{
				Anchor = Entry.second;
				return true;
			}
		}
		return false;
	}

	template<size_t Count>
	bool ReadHudNumbers(const JsValueRef* Arguments, float (&Values)[Count]) const
	{
		double Parsed[Count];
		if (!ReadNumbers(Arguments, Parsed))
		{
			return false;
		}
		for (size_t Index = 0; Index < Count; ++Index)
		{
			if (std::abs(Parsed[Index]) > (std::numeric_limits<float>::max)())
			{
				return false;
			}
			Values[Index] = static_cast<float>(Parsed[Index]);
		}
		return true;
	}

	static JsValueRef CALLBACK SetHudText(JsValueRef Function, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		return SetHudLabel(Function, bConstruct, Arguments, ArgumentCount, State, false);
	}

	static JsValueRef CALLBACK SetHudButton(JsValueRef Function, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		return SetHudLabel(Function, bConstruct, Arguments, ArgumentCount, State, true);
	}

	static JsValueRef SetHudLabel(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State, bool bButton)
	{
		auto& Self = *static_cast<FState*>(State);
		constexpr auto SignatureError = L"Expected id, text, anchor, x, y, and fontPixels.";
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 6, SignatureError, [&]
		{
			const auto Id = Self.GetString(Arguments[1]);
			const wchar_t* Text = nullptr;
			size_t TextLength = 0;
			EHudAnchor Anchor{};
			float Layout[3];
			if (Id.empty() || Self.Api.JsStringToPointer(Arguments[2], &Text, &TextLength) != JsNoError ||
				!Self.ReadHudAnchor(Arguments[3], Anchor) || !Self.ReadHudNumbers(Arguments + 4, Layout))
			{
				Self.Raise(SignatureError);
				return JS_INVALID_REFERENCE;
			}
			auto& Hud = Self.World.GetGameplayHud();
			const std::wstring_view Label{Text, TextLength};
			return Self.MakeBoolean(bButton ? Hud.SetButton(Id, Label, Anchor, Layout[0], Layout[1], Layout[2]) :
				Hud.SetText(Id, Label, Anchor, Layout[0], Layout[1], Layout[2]));
		});
	}

	static JsValueRef CALLBACK SetHudProgress(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		constexpr auto SignatureError = L"setHudProgress expects id, value, anchor, x, y, width, and height.";
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 7, SignatureError, [&]
		{
			const auto Id = Self.GetString(Arguments[1]);
			EHudAnchor Anchor{};
			float Value[1];
			float Layout[4];
			if (Id.empty() || !Self.ReadHudNumbers(Arguments + 2, Value) ||
				!Self.ReadHudAnchor(Arguments[3], Anchor) || !Self.ReadHudNumbers(Arguments + 4, Layout))
			{
				Self.Raise(SignatureError);
				return JS_INVALID_REFERENCE;
			}
			return Self.MakeBoolean(Self.World.GetGameplayHud().SetProgress(Id, Value[0], Anchor,
				Layout[0], Layout[1], Layout[2], Layout[3]));
		});
	}

	static JsValueRef CALLBACK RemoveHudElement(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		constexpr auto SignatureError = L"removeHudElement expects a nonempty element id.";
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 1, SignatureError, [&]
		{
			const auto Id = Self.GetString(Arguments[1]);
			if (Id.empty())
			{
				Self.Raise(SignatureError);
				return JS_INVALID_REFERENCE;
			}
			return Self.MakeBoolean(Self.World.GetGameplayHud().Remove(Id));
		});
	}

	static JsValueRef CALLBACK ClearHud(JsValueRef, bool bConstruct, JsValueRef*,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 0, L"clearHud expects no arguments.", [&]
		{
			Self.World.GetGameplayHud().Clear();
			return Self.GetUndefined();
		});
	}

	static JsValueRef CALLBACK RestartLevel(JsValueRef, bool bConstruct, JsValueRef*,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 0, L"restartLevel expects no arguments.", [&]
		{
			return Self.MakeBoolean(Self.World.RequestLevelRestart());
		});
	}

	static JsValueRef CALLBACK LoadLevel(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 1, L"loadLevel expects a path under Content.", [&]
		{
			const auto Path = Self.GetString(Arguments[1]);
			return Self.MakeBoolean(!ResolveGameplayContent(Path, CLevel::FileExtension).empty() &&
				Self.World.RequestGameplayLevel(Path));
		});
	}

	static JsValueRef CALLBACK GetCurrentLevel(JsValueRef, bool bConstruct, JsValueRef*,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 0, L"getCurrentLevel expects no arguments.", [&]
		{
			std::error_code Error;
			const auto& Path = Self.World.GetLevelPath();
			const auto Relative = Path.empty() ? std::filesystem::path{} :
				std::filesystem::relative(Path, FEnginePathHelper::GetEngineContentPath(), Error);
			return !Error && !Relative.empty() && *Relative.begin() != L".." ?
				Self.MakeString(Relative.generic_u8string()) : Self.GetNull();
		});
	}

	static JsValueRef CALLBACK SetGamePaused(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		constexpr auto Signature = L"setGamePaused expects a boolean.";
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 1, Signature, [&]
		{
			bool bPaused = false;
			if (Self.Api.JsBooleanToBool(Arguments[1], &bPaused) != JsNoError)
			{
				Self.Raise(Signature);
				return JS_INVALID_REFERENCE;
			}
			Self.World.SetGameplayPaused(bPaused);
			return Self.GetUndefined();
		});
	}

	static JsValueRef CALLBACK IsGamePaused(JsValueRef, bool bConstruct, JsValueRef*,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 0, L"isGamePaused expects no arguments.", [&]
		{
			return Self.MakeBoolean(Self.World.IsGameplayPaused());
		});
	}

	static JsValueRef CALLBACK WasHudButtonPressed(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 1, L"wasHudButtonPressed expects a button ID.", [&]
		{
			return Self.MakeBoolean(Self.World.GetGameplayHud().WasButtonPressed(Self.GetString(Arguments[1])));
		});
	}

	static JsValueRef CALLBACK PlaySoundEffect(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 1, L"playSound expects a WAV path under Content.", [&]
		{
			return Self.MakeBoolean(Self.Audio.Play(ResolveGameplayContent(Self.GetString(Arguments[1]), L".wav")));
		});
	}

	static JsValueRef CALLBACK SetSoundVolume(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 1, L"setSoundVolume expects a number in [0, 1].", [&]
		{
			float Volume[1];
			return Self.MakeBoolean(Self.ReadHudNumbers(Arguments + 1, Volume) && Self.Audio.SetVolume(Volume[0]));
		});
	}

	template<bool bSettings>
	static JsValueRef CALLBACK WriteData(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		constexpr auto Signature = L"Expected a storage key and a string value.";
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 2, Signature, [&]
		{
			const auto Slot = Self.GetString(Arguments[1]);
			const wchar_t* Value = nullptr;
			size_t Size = 0;
			if (Slot.empty() || Self.Api.JsStringToPointer(Arguments[2], &Value, &Size) != JsNoError)
			{
				Self.Raise(Signature);
				return JS_INVALID_REFERENCE;
			}
			if (Size > 1024 * 1024)
			{
				return Self.MakeBoolean(false);
			}
			const auto Utf8 = ToUtf8({Value, Size});
			return Self.MakeBoolean((Size == 0 || !Utf8.empty()) && WriteGameplayData(Slot, Utf8, bSettings));
		});
	}

	template<bool bSettings>
	static JsValueRef CALLBACK ReadData(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		return Self.CallEngineFunction(bConstruct, ArgumentCount, 1, L"Expected a storage key.", [&]
		{
			const auto Value = ReadGameplayData(Self.GetString(Arguments[1]), bSettings);
			const auto String = Value ? Self.MakeString(*Value) : JS_INVALID_REFERENCE;
			return String ? String : Self.GetNull();
		});
	}

	CWorld& World;
	std::string ScriptName;
	FScriptApi Api;
	JsRuntimeHandle Runtime = JS_INVALID_RUNTIME_HANDLE;
	JsContextRef Context = JS_INVALID_REFERENCE;
	JsValueRef Game = JS_INVALID_REFERENCE;
	JsValueRef BeginPlay = JS_INVALID_REFERENCE;
	JsValueRef Tick = JS_INVALID_REFERENCE;
	JsValueRef TriggerEnter = JS_INVALID_REFERENCE;
	JsValueRef TriggerExit = JS_INVALID_REFERENCE;
	FGameAudio Audio;
	PTP_TIMER Deadline = nullptr;
	std::atomic_bool bTimedOut{false};
	bool bAcceptRegistration = false;
};

FProjectScript::FProjectScript() = default;
FProjectScript::~FProjectScript() = default;

bool FProjectScript::Start(CWorld& World, const std::filesystem::path& ScriptPath, std::string& Error)
{
	auto Candidate = std::make_unique<FState>(World, ScriptPath);
	if (!Candidate->Initialize(ScriptPath, Error))
	{
		return false;
	}
	State = std::move(Candidate);
	return true;
}

bool FProjectScript::Tick(float DeltaSeconds, std::string& Error)
{
	return State->Advance(DeltaSeconds, Error);
}
