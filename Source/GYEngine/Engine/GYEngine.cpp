#include "EngineMinimal.h"
#include "EngineFactory.h"
#include "Debug/Log/SimpleLog.h"
#include "Core/AssetPackageManage.h"
#include "CoreObject/ClassObject.h"
#include "CodeReflection/ClassManage.h"
#include "Timer.h"

#if EDITOR_ENGINE
#include "Core/GameProject.h"
#include "Core/Level.h"
#include "GameplayFramework/InputActions.h"
#include <shellapi.h>
#include <cstdio>
#include <limits>
#include <string_view>

namespace
{
	bool WriteCommandReceipt(const wchar_t* Path, const std::string& Text)
	{
		if (Text.size() > (std::numeric_limits<DWORD>::max)())
		{
			std::fprintf(stderr, "The result exceeds the supported size.\n");
			return false;
		}
		const HANDLE Output = CreateFileW(Path, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (Output == INVALID_HANDLE_VALUE)
		{
			std::fprintf(stderr, "Could not create the result file (Windows error %lu).\n", GetLastError());
			return false;
		}
		DWORD BytesWritten = 0;
		const bool bWritten = WriteFile(Output, Text.data(), static_cast<DWORD>(Text.size()), &BytesWritten, nullptr) &&
			BytesWritten == Text.size();
		CloseHandle(Output);
		if (!bWritten)
		{
			DeleteFileW(Path);
			std::fprintf(stderr, "Could not completely write the result file.\n");
		}
		return bWritten;
	}

	int WriteGameDependencyManifest(int Count, wchar_t** Arguments)
	{
		const bool bUseProject = Count == 6 && std::wstring_view(Arguments[4]) == L"--project";
		if (Count != 4 && !bUseProject)
		{
			std::fprintf(stderr, "Usage: --list-game-dependencies <level> <new-manifest> [--project <file.gyproject>]\n");
			return 1;
		}
		try
		{
			CLevel Level;
			std::vector<std::filesystem::path> Files;
			std::string Error;
			if ((bUseProject && !FGameProject::Open(Arguments[5], Error)) ||
				!Level.Load(Arguments[2], Error) || !Level.CollectGameDependencies(Arguments[2], Files, Error))
			{
				std::fprintf(stderr, "%s\n", Error.c_str());
				return 1;
			}
			std::string Manifest;
			for (const auto& Path : Files)
			{
				Manifest += Path.generic_u8string();
				Manifest += '\n';
			}
			return WriteCommandReceipt(Arguments[3], Manifest) ? 0 : 1;
		}
		catch (const std::exception& Error)
		{
			std::fprintf(stderr, "Could not collect game dependencies: %s\n", Error.what());
			return 1;
		}
	}

	int ValidateInputActions(int Count, wchar_t** Arguments)
	{
		if (Count != 4)
		{
			std::fprintf(stderr, "Usage: --validate-input-actions <file> <new-receipt>\n");
			return 1;
		}
		try
		{
			const std::filesystem::path Path = Arguments[2];
			if (!std::filesystem::is_regular_file(Path))
			{
				std::fprintf(stderr, "The input actions file does not exist or is not a regular file.\n");
				return 1;
			}
			FInputActionMap Actions;
			std::string Error;
			if (!Actions.Load(Path, Error))
			{
				std::fprintf(stderr, "%s\n", Error.c_str());
				return 1;
			}
			return WriteCommandReceipt(Arguments[3], "ok\n") ? 0 : 1;
		}
		catch (const std::exception& Error)
		{
			std::fprintf(stderr, "Could not validate the input actions: %s\n", Error.what());
			return 1;
		}
	}

	int RunProjectCommand(std::wstring_view Mode, int Count, wchar_t** Arguments)
	{
		const bool bCreate = Mode == L"--create-project";
		const bool bEnableTypeScript = Mode == L"--enable-typescript";
		const bool bGenerateSolution = Mode == L"--generate-project-solution";
		const bool bSetStartup = Mode == L"--set-project-startup";
		const bool bGetLaunch = Mode == L"--get-project-launch";
		if (Count != (bCreate || bEnableTypeScript || bGenerateSolution ? 3 : 4))
		{
			std::fprintf(stderr,
				"Usage: --create-project <project> | --enable-typescript <project> | --generate-project-solution <project> | "
				"--get-project-startup <project> <new-receipt> | --set-project-startup <project> <level> | "
				"--get-project-launch <project> <new-receipt>\n");
			return 1;
		}
		try
		{
			std::string Error;
			FGameProject Project;
			bool bSuccess;
			if (bCreate)
			{
				bSuccess = FGameProject::Create(Arguments[2], Error);
			}
			else if (bEnableTypeScript)
			{
				bSuccess = FGameProject::EnableTypeScript(Arguments[2], Error);
			}
			else if (bGenerateSolution)
			{
				bSuccess = FGameProject::GenerateSolution(Arguments[2], Error);
			}
			else if (bSetStartup)
			{
				bSuccess = FGameProject::Open(Arguments[2], Error) && FGameProject::SetStartupLevel(Arguments[3], Error);
			}
			else
			{
				bSuccess = FGameProject::Read(Arguments[2], Project, Error);
			}
			if (!bSuccess)
			{
				std::fprintf(stderr, "%s\n", Error.c_str());
				return 1;
			}
			if (bCreate || bEnableTypeScript || bGenerateSolution || bSetStartup)
			{
				return 0;
			}
			std::string Receipt = Project.StartupLevel.generic_u8string() + '\n';
			if (bGetLaunch)
			{
				Receipt += GetRenderPipelineName(Project.RenderPipeline);
				Receipt += '\n';
			}
			return WriteCommandReceipt(Arguments[3], Receipt) ? 0 : 1;
		}
		catch (const std::exception& Error)
		{
			std::fprintf(stderr, "Could not process the game project: %s\n", Error.what());
			return 1;
		}
	}
}
#endif

int InitializeEngine(CEngine* InEngine,HINSTANCE hInstance, HINSTANCE prevInstance, PSTR cmdLine, int showCmd)
{
#if defined(_WIN32)
	FWinMainCommandParameters WinMainParameters(hInstance, prevInstance, cmdLine, showCmd);
#endif 

	//更新所有Class 为了蓝图反射
	// guoyu:资源包反序列化依赖反射类型的默认对象和字段描述，因此启动时先创建这些默认对象。
	for (int i = 0; i < FClassManage::GetNum(); i++)
	{
		if (CClassObject* InObjectClass = FClassManage::GetClassByIndex(i))
		{
			InObjectClass->GetDefaultObject();
		}
	}

	int ReturnValue = InEngine->PreInitialize(
#if defined(_WIN32)
		WinMainParameters
#endif 
	);

	if (ReturnValue != 0)
	{
		Engine_Log_Error("[%i]Engine pre initialization error, check and initialization problem.", ReturnValue);
		return ReturnValue;
	}

	ReturnValue = InEngine->Initialize(
#if defined(_WIN32)
		WinMainParameters
#endif 
	);
	if (ReturnValue != 0)
	{
		Engine_Log_Error("[%i]Engine initialization error, please check the initialization problem.", ReturnValue);
		return ReturnValue;
	}

	//初始化我们的资产
	FAssetPackageManage::Get()->Initialize();

	ReturnValue = InEngine->PostInitialize();
	if (ReturnValue != 0)
	{
		Engine_Log_Error("[%i]Engine post initialization error, please check the initialization problem.", ReturnValue);
		return ReturnValue;
	}

	return ReturnValue;
}

void TickEngine(CEngine* InEngine, float DeltaTime)
{
	FAssetPackageManage::Tick(DeltaTime);

	InEngine->Tick(DeltaTime);

}

int ShutdownEngine(CEngine* InEngine)
{
	int ReturnValue = InEngine->PreShutdown();
	if (ReturnValue != 0)
	{
		Engine_Log_Error("[%i]Engine pre exit failed.", ReturnValue);
		return ReturnValue;
	}

	ReturnValue = InEngine->Shutdown();
	if (ReturnValue != 0)
	{
		Engine_Log_Error("[%i]Engine exit failed.", ReturnValue);
		return ReturnValue;
	}

	ReturnValue = InEngine->PostShutdown();
	if (ReturnValue != 0)
	{
		Engine_Log_Error("[%i]Engine post exit failed.", ReturnValue);
		return ReturnValue;
	}

	return ReturnValue;
}

CEngine* Engine = NULL;
std::unique_ptr<FTimer> Timer = std::make_unique<FTimer>();

//hInstance 自己的实例
//prevInstance 上次的实例
//cmdLine 传递命令
//showCmd 多少条cmd
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE prevInstance, PSTR cmdLine, int showCmd)
{
#if EDITOR_ENGINE
	int ArgumentCount = 0;
	if (auto* Arguments = CommandLineToArgvW(GetCommandLineW(), &ArgumentCount))
	{
		const std::wstring_view Mode = ArgumentCount > 1 ? Arguments[1] : L"";
		const bool bDependencyCommand = Mode == L"--list-game-dependencies";
		const bool bInputCommand = Mode == L"--validate-input-actions";
		const bool bProjectCommand = Mode == L"--create-project" || Mode == L"--get-project-startup" || Mode == L"--get-project-launch" ||
			Mode == L"--enable-typescript" || Mode == L"--set-project-startup" || Mode == L"--generate-project-solution";
		const int Result = bDependencyCommand ? WriteGameDependencyManifest(ArgumentCount, Arguments) :
			bInputCommand ? ValidateInputActions(ArgumentCount, Arguments) :
			bProjectCommand ? RunProjectCommand(Mode, ArgumentCount, Arguments) : 0;
		LocalFree(Arguments);
		if (bDependencyCommand || bInputCommand || bProjectCommand)
		{
			return Result;
		}
	}
#endif
	Engine = FEngineFactory::CreateEngine();
	if (!Engine)
	{
		return 1;
	}

	int ReturnValue = InitializeEngine(Engine, hInstance, prevInstance, cmdLine, showCmd);
	if (ReturnValue == 0)
	{
		MSG EngineMsg = {};
		Timer->Reset();

		// guoyu:优先处理窗口消息，消息队列为空时再推进一帧。
		while (true)
		{
			if (PeekMessage(&EngineMsg, nullptr, 0, 0, PM_REMOVE))
			{
				if (EngineMsg.message == WM_QUIT)
				{
					ReturnValue = static_cast<int>(EngineMsg.wParam);
					break;
				}

				TranslateMessage(&EngineMsg);
				DispatchMessage(&EngineMsg);
			}
			else
			{
				Timer->Tick();
				TickEngine(Engine, Timer->GetDeltaTime());
			}
		}

		// guoyu:清理仍需执行，主循环已经记录的错误码优先于清理阶段的结果。
		const int ExitResult = ShutdownEngine(Engine);
		if (ReturnValue == 0)
		{
			ReturnValue = ExitResult;
		}
	}

	Engine_Log("[%i]The engine has exited.", ReturnValue);
	return ReturnValue;
}
