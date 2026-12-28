#include "EngineMinimal.h"
#include "EngineFactory.h"
#include "Debug/Log/SimpleLog.h"
#include "Core/AssetPackageManage.h"
#include "CoreObject/ClassObject.h"
#include "CodeReflection/ClassManage.h"
#include "Timer.h"

#if EDITOR_ENGINE
#include "Core/Level.h"
#include <shellapi.h>
#include <cstdio>
#include <limits>
#include <string_view>

namespace
{
	int WriteGameDependencyManifest(int Count, wchar_t** Arguments)
	{
		if (Count != 4)
		{
			std::fprintf(stderr, "Usage: --list-game-dependencies <level> <new-manifest>\n");
			return 1;
		}
		try
		{
			CLevel Level;
			std::vector<std::filesystem::path> Files;
			std::string Error;
			if (!Level.Load(Arguments[2], Error) || !Level.CollectGameDependencies(Arguments[2], Files, Error))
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
			if (Manifest.size() > (std::numeric_limits<DWORD>::max)())
			{
				std::fprintf(stderr, "The dependency manifest exceeds the supported size.\n");
				return 1;
			}
			const HANDLE Output = CreateFileW(Arguments[3], GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (Output == INVALID_HANDLE_VALUE)
			{
				std::fprintf(stderr, "Could not create the dependency manifest (Windows error %lu).\n", GetLastError());
				return 1;
			}
			DWORD BytesWritten = 0;
			const bool bWritten = WriteFile(Output, Manifest.data(), static_cast<DWORD>(Manifest.size()), &BytesWritten, nullptr) &&
				BytesWritten == Manifest.size();
			CloseHandle(Output);
			if (!bWritten)
			{
				DeleteFileW(Arguments[3]);
				std::fprintf(stderr, "Could not completely write the dependency manifest.\n");
				return 1;
			}
			return 0;
		}
		catch (const std::exception& Error)
		{
			std::fprintf(stderr, "Could not collect game dependencies: %s\n", Error.what());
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
		const bool bDependencyCommand = ArgumentCount > 1 && std::wstring_view(Arguments[1]) == L"--list-game-dependencies";
		const int Result = bDependencyCommand ? WriteGameDependencyManifest(ArgumentCount, Arguments) : 0;
		LocalFree(Arguments);
		if (bDependencyCommand)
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
