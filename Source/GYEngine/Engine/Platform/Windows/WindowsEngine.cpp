#include "WindowsEngine.h"
#include "CoreObject/CoreMinimalObject.h"

#include "../../Core/Construction/MacroConstruction.h"
#include "../../Debug/EngineDebug.h"
#include "../../Config/EngineRenderConfig.h"
#include "../../Rendering/Core/Rendering.h"
#include "../../Core/DefaultScene.h"
#include "../../Core/World.h"
#include "../../Core/Camera.h"
#include "../../Mesh/Core/MeshManage.h"
#include "../../Rendering/Enigne/DirectX/DirectX12RenderingEngine.h"
#include "../../Component/Input/Input.h"

#if EDITOR_ENGINE
#include "../../../EditorEngine/EditorEngine.h"
#endif

#if defined(_WIN32)
#include "WindowsMessageProcessing.h"


CWindowsEngine::CWindowsEngine()
	:RenderingEngine(new CDirectX12RenderingEngine())
#if EDITOR_ENGINE
	,EditorEngine(new CEditorEngine())
#endif // 0

{
	
}

CWindowsEngine::~CWindowsEngine()
{
	delete RenderingEngine;
}

int CWindowsEngine::PreInitialize(FWinMainCommandParameters InParameters)
{
	//自适应屏幕大小绑定
	OnResetSizeDelegate.AddFunction(this, &CWindowsEngine::OnResize);

	InitializeEnginePaths();

	//日志系统初始化
	std::string LogPath = 
		FEnginePathHelper::ResolveAbsolutePath(
		FEnginePathHelper::GetEngineLogsPath());

	init_log_system(LogPath.c_str());
	Engine_Log("Log Init.");

	//处理命令


	Engine_Log("Engine pre initialization complete.");

	//渲染引擎初始化
	return RenderingEngine->PreInitialize(InParameters);
}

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
	// Actor creation can record uploads on the initialization command list.
	if (!RenderingEngine->BeginSceneUpload())
	{
		return 1;
	}

#if EDITOR_ENGINE
	EditorEngine->InitializeOperationHandles(*World);
#endif
	PopulateDefaultScene(*World);

	const int Result = RenderingEngine->PostInitialize();
	if (Result != 0)
	{
		return Result;
	}

	Engine_Log("Default scene ready: %u actors (including environment and editor helpers).",
		static_cast<unsigned int>(World->GetActors().size()));

	for (auto& Tmp : GObjects)
	{
		Tmp->OnInitialize();
	}

	bRenderingReady = true;
	Engine_Log("Engine post initialization complete.");
	return 0;
}

void CWindowsEngine::Tick(float DeltaTime)
{
	if (IsIconic(MainWindowHandle))
	{
		// Keep pumping window messages while drawing is suspended.
		Sleep(16);
		return;
	}

	for (auto& Tmp : GObjects)
	{
		if (Tmp->IsTick())
		{
			Tmp->Tick(DeltaTime);
		}
	}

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

void CWindowsEngine::OnResize(int InWidth, int InHeight)
{
	// guoyu:窗口创建阶段也可能收到尺寸消息，渲染器初始化完成后才允许重建缓冲区。
	if (!bRenderingReady || InWidth < 2 || InHeight < 2)
	{
		return;
	}

	FEngineRenderConfig* RenderConfig = FEngineRenderConfig::GetRenderConfig();
	RenderConfig->ClientWidth = InWidth;
	RenderConfig->ClientHeight = InHeight;
	RenderingEngine->OnResize(InWidth, InHeight);

#if EDITOR_ENGINE
	EditorEngine->OnResize(InWidth, InHeight);
#endif
}

int CWindowsEngine::PreShutdown()
{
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

	//Content
	CreateFileDirectory(FEnginePathHelper::GetEngineContentPath());

	//反射代码路径
	CreateFileDirectory(FEnginePathHelper::GetEngineCodeReflectionPath());

	wstring ShadersPathW = FEnginePathHelper::GetEngineShadersPath();
	char ShaderPath[1024] = { 0 };
	wchar_t_to_char(ShaderPath,1024, ShadersPathW.c_str());
	CreateFileDirectory(ShaderPath);

	CreateFileDirectory(FEnginePathHelper::GetEngineBinariesPath());
}

CMeshManage* CWindowsEngine::GetMeshManage() const
{
	return RenderingEngine->GetMeshManage();
}

bool CWindowsEngine::CreateMainWindow(FWinMainCommandParameters InParameters)
{
	// guoyu:先启用 DPI 感知，随后读取显示器工作区和真实客户区像素。
	ImGui_ImplWin32_EnableDpiAwareness();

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

	constexpr DWORD WindowStyle = WS_OVERLAPPEDWINDOW;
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
	if (WorkWidth > 0 && WorkHeight > 0)
	{
		// guoyu:用工作区确定启动屏幕，并为取消最大化保留居中的窗口位置。
		WindowWidth = WorkWidth * 4 / 5;
		WindowHeight = WorkHeight * 4 / 5;
		WindowX = WorkArea.left + (WorkWidth - WindowWidth) / 2;
		WindowY = WorkArea.top + (WorkHeight - WindowHeight) / 2;
	}

	MainWindowHandle = CreateWindowExW(
		0, EngineWindowName, EngineWindowName, WindowStyle,
		WindowX, WindowY, WindowWidth, WindowHeight,
		nullptr, nullptr, InParameters.HInstance, nullptr);
	if (!MainWindowHandle)
	{
		const DWORD Error = GetLastError();
		Engine_Log_Error("CreateWindowExW failed (Win32 error %lu).", Error);
		MessageBox(nullptr, L"Could not create the GYEngine window.", L"GYEngine", MB_OK | MB_ICONERROR);
		return false;
	}

	ShowWindow(MainWindowHandle, SW_SHOWMAXIMIZED);
	if (!IsZoomed(MainWindowHandle))
	{
		// 第一次调用可能由启动器提供的 STARTUPINFO 覆盖。
		ShowWindow(MainWindowHandle, SW_SHOWMAXIMIZED);
	}

	//窗口是脏的，刷新一下
	UpdateWindow(MainWindowHandle);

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