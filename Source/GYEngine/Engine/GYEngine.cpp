#include "EngineMinimal.h"
#include "EngineFactory.h"
#include "Debug/Log/SimpleLog.h"
#include "Core/AssetPackageManage.h"
#include "CoreObject/ClassObject.h"
#include "CodeReflection/ClassManage.h"
#include "Timer.h"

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
