#include "ProjectScript.h"
#include "Camera.h"
#include "World.h"
#include "../Actor/CameraActor.h"
#include "../Actor/Core/ActorObject.h"

#define USE_EDGEMODE_JSRT
#include <jsrt.h>
#undef USE_EDGEMODE_JSRT

#include <atomic>
#include <climits>
#include <cmath>
#include <fstream>
#include <string_view>

namespace
{
	// Resolve the Windows SDK's Edge-mode API from the system DLL only when a project uses scripts.
#define GY_SCRIPT_API(Function) \
	Function(JsCreateRuntime) Function(JsDisposeRuntime) Function(JsCreateContext) \
	Function(JsGetCurrentContext) Function(JsSetCurrentContext) Function(JsGetGlobalObject) \
	Function(JsCreateObject) Function(JsCreateFunction) Function(JsGetPropertyIdFromName) \
	Function(JsSetProperty) Function(JsGetProperty) Function(JsGetValueType) Function(JsAddRef) \
	Function(JsGetUndefinedValue) Function(JsBoolToBoolean) Function(JsNumberToDouble) \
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
			const auto Init = GetCallback(L"beginPlay", BeginPlay);
			return Init == JsNoError ? GetCallback(L"tick", Tick) : Init;
		}), "register callbacks", Error) && Call(BeginPlay, nullptr, "beginPlay", Error);
	}

	bool Advance(float DeltaSeconds, std::string& Error)
	{
		if (Tick == JS_INVALID_REFERENCE)
		{
			return true;
		}
		FScriptContextScope Scope(Api, Context);
		JsValueRef Delta = JS_INVALID_REFERENCE;
		if (!Scope || Api.JsDoubleToNumber(DeltaSeconds, &Delta) != JsNoError)
		{
			Error = ScriptName + ": could not prepare the tick callback.";
			return false;
		}
		return Call(Tick, Delta, "tick", Error);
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
			Raise(L"beginPlay and tick must be functions when supplied.");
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
		JsValueRef Result = JS_INVALID_REFERENCE;
		Self.Api.JsGetUndefinedValue(&Result);
		return Result;
	}

	static JsValueRef CALLBACK SetActorRotation(JsValueRef, bool bConstruct, JsValueRef* Arguments,
		unsigned short ArgumentCount, void* State)
	{
		auto& Self = *static_cast<FState*>(State);
		try
		{
			if (bConstruct || ArgumentCount != 5)
			{
				Self.Raise(L"Expected an actor name and three finite rotation angles.");
				return JS_INVALID_REFERENCE;
			}
			const auto Name = Self.GetString(Arguments[1]);
			double Angles[3]{};
			for (int Index = 0; Index < 3; ++Index)
			{
				if (Name.empty() || Self.Api.JsNumberToDouble(Arguments[Index + 2], &Angles[Index]) != JsNoError ||
					!std::isfinite(Angles[Index]))
				{
					Self.Raise(L"Expected an actor name and three finite rotation angles.");
					return JS_INVALID_REFERENCE;
				}
			}
			GActorObject* Target = nullptr;
			for (auto* Actor : Self.World.GetActors())
			{
				if (Actor && Actor->IsLevelActor() && Actor->GetName() == Name)
				{
					if (Target)
					{
						Target = nullptr;
						break;
					}
					Target = Actor;
				}
			}
			if (Target)
			{
				Target->SetRotation(frotator(static_cast<float>(std::fmod(Angles[0], 360.0)),
					static_cast<float>(std::fmod(Angles[1], 360.0)), static_cast<float>(std::fmod(Angles[2], 360.0))));
				if (auto* SceneCamera = dynamic_cast<GCameraActor*>(Target); SceneCamera && SceneCamera->IsStartupCamera())
				{
					Self.World.GetCamera()->SetGameplayView(*SceneCamera);
				}
			}
			JsValueRef Result = JS_INVALID_REFERENCE;
			Self.Api.JsBoolToBoolean(Target != nullptr, &Result);
			return Result;
		}
		catch (...)
		{
			Self.Raise(L"Could not set actor rotation.");
			return JS_INVALID_REFERENCE;
		}
	}

	CWorld& World;
	std::string ScriptName;
	FScriptApi Api;
	JsRuntimeHandle Runtime = JS_INVALID_RUNTIME_HANDLE;
	JsContextRef Context = JS_INVALID_REFERENCE;
	JsValueRef Game = JS_INVALID_REFERENCE;
	JsValueRef BeginPlay = JS_INVALID_REFERENCE;
	JsValueRef Tick = JS_INVALID_REFERENCE;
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
