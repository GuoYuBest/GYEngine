#include "DirectXRenderingEngine.h"
#include "CoreObject/CoreMinimalObject.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <locale>
#include "../../../../Config/EngineRenderConfig.h"
#if EDITOR_ENGINE
#include "../../../../Component/Mesh/Core/MeshComponentType.h"
#include "../../../../../EditorEngine/EditorEngine.h"
#endif
#include "../../../../Rendering/Core/Rendering.h"
#include "../../../../Mesh/Core/MeshManage.h"
#include "../../../../Core/World.h"
#include "../../../../Manage/LightManage.h"
#include "../../../../Core/Camera.h"
#include "../../../../Core/Construction/MacroConstruction.h"
#include "../../../../Shader/Core/Shader.h"
#include "CoreMacro.h"

#if defined(_WIN32)
#include "../../../../Core/WinMainCommandParameters.h"
#include <wincodec.h>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace
{
	constexpr UINT LightingBaselineWarmupFrames = 30;
	constexpr UINT LightingBaselineSampleFrames = 120;
	constexpr UINT LightingBaselineTotalFrames = LightingBaselineWarmupFrames + LightingBaselineSampleFrames;
	constexpr UINT LightingBaselineQueryCount = LightingBaselineSampleFrames * 2;
	constexpr UINT64 LightingBaselineTimestampBytes = LightingBaselineQueryCount * sizeof(UINT64);
	constexpr float LightingBaselineExposureEV = 0.f;
	constexpr UINT FrameTimestampCount = static_cast<UINT>(EFrameGpuMarker::Count);
	constexpr UINT64 FrameTimestampBytes = FrameTimestampCount * sizeof(UINT64);
	constexpr UINT GameplayHudSrvIndex = 4;
	constexpr double FrameRateWindowSeconds = 0.25;
	constexpr auto VideoMemorySampleInterval = std::chrono::seconds(1);

	constexpr UINT ScreenReflectionFlag = 1;
	constexpr UINT ScreenIndirectLightingFlag = 2;

	struct FScreenLightingConstants
	{
		XMFLOAT4X4 Projection;
		XMFLOAT4X4 InverseProjection;
		XMFLOAT4X4 View;
		UINT Flags;
	};

	static_assert(sizeof(FScreenLightingConstants) == sizeof(UINT) * 49);

	class FScopedComInitialization
	{
	public:
		~FScopedComInitialization()
		{
			if (SUCCEEDED(Result))
			{
				CoUninitialize();
			}
		}

		const HRESULT Result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	};

	HRESULT WriteLightingBaselinePng(const std::filesystem::path& Path, UINT Width, UINT Height,
		const BYTE* Pixels, UINT SourceStride)
	{
		const FScopedComInitialization Com;
		if (FAILED(Com.Result) && Com.Result != RPC_E_CHANGED_MODE)
		{
			return Com.Result;
		}

		ComPtr<IWICImagingFactory> Factory;
		ComPtr<IWICStream> Stream;
		ComPtr<IWICBitmapEncoder> Encoder;
		ComPtr<IWICBitmapFrameEncode> Frame;
		WICPixelFormatGUID Format = GUID_WICPixelFormat32bppBGRA;
		HRESULT Result;
		if (FAILED(Result = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&Factory))) ||
			FAILED(Result = Factory->CreateStream(&Stream)) ||
			FAILED(Result = Stream->InitializeFromFilename(Path.c_str(), GENERIC_WRITE)) ||
			FAILED(Result = Factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &Encoder)) ||
			FAILED(Result = Encoder->Initialize(Stream.Get(), WICBitmapEncoderNoCache)) ||
			FAILED(Result = Encoder->CreateNewFrame(&Frame, nullptr)) ||
			FAILED(Result = Frame->Initialize(nullptr)) ||
			FAILED(Result = Frame->SetSize(Width, Height)) ||
			FAILED(Result = Frame->SetPixelFormat(&Format)))
		{
			return Result;
		}
		if (Format != GUID_WICPixelFormat32bppBGRA)
		{
			return WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;
		}

		// Convert each RGBA row to the native PNG encoder's BGRA format, skipping D3D12 row padding.
		std::vector<BYTE> Row(Width * 4);
		for (UINT Y = 0; Y < Height; ++Y)
		{
			const BYTE* Source = Pixels + static_cast<size_t>(Y) * SourceStride;
			for (UINT X = 0; X < Width; ++X, Source += 4)
			{
				const UINT Pixel = X * 4;
				Row[Pixel] = Source[2];
				Row[Pixel + 1] = Source[1];
				Row[Pixel + 2] = Source[0];
				Row[Pixel + 3] = Source[3];
			}
			const auto RowBytes = static_cast<UINT>(Row.size());
			Result = Frame->WritePixels(1, RowBytes, RowBytes, Row.data());
			if (FAILED(Result))
			{
				return Result;
			}
		}
		Result = Frame->Commit();
		return FAILED(Result) ? Result : Encoder->Commit();
	}
}

struct CDirectXRenderingEngine::FSceneReplacement
{
	~FSceneReplacement()
	{
		if (PreviousMeshManage)
		{
			PreviousMeshManage->ReleaseInstanceReflection();
		}
		if (PreviousLightManage)
		{
			PreviousLightManage->ReleaseInstanceReflection();
		}
	}

	std::unique_ptr<CMeshManage> PreviousMeshManage;
	std::unique_ptr<CLightManage> PreviousLightManage;
	ComPtr<ID3D12CommandAllocator> PreviousAllocator;
	ComPtr<ID3D12GraphicsCommandList> PreviousCommandList;
	ComPtr<ID3D12DescriptorHeap> PreviousRTVHeap;
	ComPtr<ID3D12DescriptorHeap> PreviousDSVHeap;
	bool bRecording = true;
#if EDITOR_ENGINE
	bool bBackBuffersChanged = false;
#endif
	UINT64 SubmittedFenceValue = 0;
};

CDirectXRenderingEngine::CDirectXRenderingEngine()
	:CurrentFenceIndex(0)
	, M4XQualityLevels(1)
	, bMSAA4XEnabled(false)
	, BackBufferFormat(DXGI_FORMAT::DXGI_FORMAT_R8G8B8A8_UNORM)
	, DepthStencilFormat(DXGI_FORMAT::DXGI_FORMAT_D24_UNORM_S8_UINT)
{
	for (int i = 0; i < FEngineRenderConfig::GetRenderConfig()->SwapChainCount; i++)
	{
		SwapChainBuffer.push_back(ComPtr<ID3D12Resource>());
	}

	bTick = false;

	BUILD_OBJECT_PARAMETERS_BY_NO_COMPONENT(, this);
	MeshManage = CreateObject<CMeshManage>(Param,new CMeshManage());
	LightManage = CreateObject<CLightManage>(Param, new CLightManage());
}

CDirectXRenderingEngine::~CDirectXRenderingEngine()
{
	CancelSceneReplacement();
	if (SceneReplacement)
	{
		// The queue failed to signal while the device remained alive. Keep both
		// pipelines and submitted objects valid until fatal process teardown.
		SceneReplacement.release();
		GraphicsCommandList.Detach();
		CommandAllocator.Detach();
		RTVHeap.Detach();
		DSVHeap.Detach();
		CommandQueue.Detach();
		Fence.Detach();
		return;
	}
	delete MeshManage;
	delete LightManage;
}

int CDirectXRenderingEngine::PreInitialize(FWinMainCommandParameters InParameters)
{
	Engine_Log("DirectXRenderingEngine pre initialization complete.");
	return 0;
}

int CDirectXRenderingEngine::Initialize(FWinMainCommandParameters InParameters)
{
	const FEngineRenderConfig* RenderConfig = FEngineRenderConfig::GetRenderConfig();
	if (!InitializeDirect3D() || !BuildToneMapPipeline() ||
		!ResizeBackBuffers(RenderConfig->ClientWidth, RenderConfig->ClientHeight) ||
		(!LightingBaselineOutputDirectory.empty() && !InitializeLightingBaseline()))
	{
		return 1;
	}

	if (bEditorRenderingEnabled && LightingBaselineOutputDirectory.empty())
	{
		InitializeFrameTiming();
		// 查询设备所在适配器的 DXGI 本地内存段，包含当前进程的用量与预算。
		DXGIFactory->EnumAdapterByLuid(D3dDevice->GetAdapterLuid(), IID_PPV_ARGS(&VideoMemoryAdapter));
	}
	MeshManage->Initialize();

	Engine_Log("DirectXRenderingEngine initialization complete.");

	return 0;
}

bool CDirectXRenderingEngine::BeginSceneUpload()
{
	Engine_Log("Engine post initialization complete.");
	return CheckRenderResult(GraphicsCommandList->Reset(CommandAllocator.Get(), nullptr),
		"GraphicsCommandList::Reset (initialization)");
}

int CDirectXRenderingEngine::PostInitialize()
{
	MeshManage->BuildMesh();
	if (!CheckRenderResult(MeshManage->GetRenderingPipeline()->GetDeferredBuildResult(), "Build deferred render pipeline"))
	{
		return 1;
	}

#if EDITOR_ENGINE
	if (bEditorRenderingEnabled && !CheckRenderResult(EditorPipeline.Initialize(), "Initialize editor rendering"))
	{
		return 1;
	}
#endif

	if (!CheckRenderResult(GraphicsCommandList->Close(), "GraphicsCommandList::Close (initialization)"))
	{
		return 1;
	}

	ID3D12CommandList* CommandList[] = { GraphicsCommandList.Get() };
	CommandQueue->ExecuteCommandLists(_countof(CommandList), CommandList);

	if (!WaitForGPUCommands())
	{
		return 1;
	}

	return 0;
}

bool CDirectXRenderingEngine::BeginSceneReplacement([[maybe_unused]] bool bReplacePlayingScene)
{
#if EDITOR_ENGINE
	if (PlayEditorScene && !bReplacePlayingScene)
	{
		return false;
	}
#endif
	if (SceneReplacement || bRenderFailed || !WaitForGPUCommands())
	{
		return false;
	}

	// Build the candidate with its own command list and descriptor slots. The active
	// pipeline keeps its resources and CPU descriptor handles until the switch commits.
	ComPtr<ID3D12CommandAllocator> NewAllocator;
	ComPtr<ID3D12GraphicsCommandList> NewCommandList;
	ComPtr<ID3D12DescriptorHeap> NewRTVHeap;
	ComPtr<ID3D12DescriptorHeap> NewDSVHeap;
	const auto RTVDescription = RTVHeap->GetDesc();
	const auto DSVDescription = DSVHeap->GetDesc();
	HRESULT Result;
	if (FAILED(Result = D3dDevice->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&NewAllocator))) ||
		FAILED(Result = D3dDevice->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, NewAllocator.Get(),
			nullptr, IID_PPV_ARGS(&NewCommandList))) ||
		FAILED(Result = D3dDevice->CreateDescriptorHeap(&RTVDescription, IID_PPV_ARGS(&NewRTVHeap))) ||
		FAILED(Result = D3dDevice->CreateDescriptorHeap(&DSVDescription, IID_PPV_ARGS(&NewDSVHeap))))
	{
		Engine_Log_Error("Could not allocate Level rendering resources (HRESULT 0x%08X).", static_cast<unsigned int>(Result));
		return false;
	}
	D3dDevice->CopyDescriptorsSimple(static_cast<UINT>(SwapChainBuffer.size()),
		NewRTVHeap->GetCPUDescriptorHandleForHeapStart(), RTVHeap->GetCPUDescriptorHandleForHeapStart(), RTVDescription.Type);
	D3dDevice->CopyDescriptorsSimple(1,
		NewDSVHeap->GetCPUDescriptorHandleForHeapStart(), DSVHeap->GetCPUDescriptorHandleForHeapStart(), DSVDescription.Type);

	auto Replacement = std::make_unique<FSceneReplacement>();
	Replacement->PreviousMeshManage.reset(MeshManage);
	Replacement->PreviousLightManage.reset(LightManage);
	Replacement->PreviousAllocator = std::move(CommandAllocator);
	Replacement->PreviousCommandList = std::move(GraphicsCommandList);
	Replacement->PreviousRTVHeap = std::move(RTVHeap);
	Replacement->PreviousDSVHeap = std::move(DSVHeap);
	SceneReplacement = std::move(Replacement);
	CommandAllocator = std::move(NewAllocator);
	GraphicsCommandList = std::move(NewCommandList);
	RTVHeap = std::move(NewRTVHeap);
	DSVHeap = std::move(NewDSVHeap);

	BUILD_OBJECT_PARAMETERS_BY_NO_COMPONENT(, this);
	MeshManage = CreateObject<CMeshManage>(Param, new CMeshManage());
	LightManage = CreateObject<CLightManage>(Param, new CLightManage());
	MeshManage->Initialize();
	return true;
}

bool CDirectXRenderingEngine::CommitSceneReplacement()
{
	if (!FinishSceneReplacement())
	{
		return false;
	}
	SceneReplacement.reset();
	return true;
}

bool CDirectXRenderingEngine::FinishSceneReplacement()
{
	if (!SceneReplacement || !SceneReplacement->bRecording)
	{
		return false;
	}
	MeshManage->BuildMesh();
	SceneReplacement->bRecording = false;
	const HRESULT Result = GraphicsCommandList->Close();
	if (FAILED(Result))
	{
		Engine_Log_Error("Could not record Level rendering resources (HRESULT 0x%08X).", static_cast<unsigned int>(Result));
		return false;
	}
	if (FAILED(MeshManage->GetRenderingPipeline()->GetDeferredBuildResult()))
	{
		return false;
	}
	ID3D12CommandList* CommandList[] = { GraphicsCommandList.Get() };
	SceneReplacement->SubmittedFenceValue = ++CurrentFenceIndex;
	CommandQueue->ExecuteCommandLists(_countof(CommandList), CommandList);
	if (!CheckRenderResult(CommandQueue->Signal(Fence.Get(), SceneReplacement->SubmittedFenceValue), "Signal Level upload"))
	{
		return false;
	}
	// The queue has accepted the fence. Keep the candidate alive until GPU
	// completion without relying on allocating or waiting on a host event.
	UINT64 CompletedValue = Fence->GetCompletedValue();
	while (CompletedValue < SceneReplacement->SubmittedFenceValue)
	{
		if (FAILED(D3dDevice->GetDeviceRemovedReason()))
		{
			return CheckRenderResult(DXGI_ERROR_DEVICE_REMOVED, "Wait for Level upload");
		}
		Sleep(1);
		CompletedValue = Fence->GetCompletedValue();
	}
	if (CompletedValue == UINT64_MAX)
	{
		return CheckRenderResult(DXGI_ERROR_DEVICE_REMOVED, "Wait for Level upload");
	}

	GraphicsCommandList = std::move(SceneReplacement->PreviousCommandList);
	CommandAllocator = std::move(SceneReplacement->PreviousAllocator);
	ScreenLightingNormalTexture = nullptr;
	SuspendFramePerformance();
	return true;
}

void CDirectXRenderingEngine::CancelSceneReplacement()
{
	if (!SceneReplacement)
	{
		return;
	}
	if (SceneReplacement->SubmittedFenceValue &&
		Fence->GetCompletedValue() < SceneReplacement->SubmittedFenceValue &&
		SUCCEEDED(D3dDevice->GetDeviceRemovedReason()))
	{
		// On a fatal submission error, no frame will reuse these resources. Keep
		// their ownership if the failed queue has not proven the GPU is done.
		return;
	}
	if (SceneReplacement->bRecording)
	{
		GraphicsCommandList->Close();
	}
	GraphicsCommandList = std::move(SceneReplacement->PreviousCommandList);
	CommandAllocator = std::move(SceneReplacement->PreviousAllocator);
	RestoreSceneResources(*SceneReplacement);
	SceneReplacement.reset();
}

void CDirectXRenderingEngine::RestoreSceneResources(FSceneReplacement& Previous)
{
	RTVHeap = std::move(Previous.PreviousRTVHeap);
	DSVHeap = std::move(Previous.PreviousDSVHeap);
	MeshManage->ReleaseInstanceReflection();
	LightManage->ReleaseInstanceReflection();
	delete MeshManage;
	delete LightManage;
	MeshManage = Previous.PreviousMeshManage.release();
	LightManage = Previous.PreviousLightManage.release();
}

#if EDITOR_ENGINE
bool CDirectXRenderingEngine::CommitSceneReplacementForPlay()
{
	if (PlayEditorScene || !FinishSceneReplacement())
	{
		return false;
	}
	PlayEditorScene = std::move(SceneReplacement);
	return true;
}

bool CDirectXRenderingEngine::EndPlayScene()
{
	if (!PlayEditorScene || bRenderFailed || !WaitForGPUCommands())
	{
		return false;
	}

	const bool bBackBuffersChanged = PlayEditorScene->bBackBuffersChanged;
	if (bBackBuffersChanged)
	{
		// The swap chain and main depth buffer are shared. Refresh the reserved
		// prefix of each heap while keeping the editor pipeline's private slots.
		D3dDevice->CopyDescriptorsSimple(static_cast<UINT>(SwapChainBuffer.size()),
			PlayEditorScene->PreviousRTVHeap->GetCPUDescriptorHandleForHeapStart(),
			RTVHeap->GetCPUDescriptorHandleForHeapStart(), D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
		D3dDevice->CopyDescriptorsSimple(1,
			PlayEditorScene->PreviousDSVHeap->GetCPUDescriptorHandleForHeapStart(),
			DSVHeap->GetCPUDescriptorHandleForHeapStart(), D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
	}

	RestoreSceneResources(*PlayEditorScene);
	PlayEditorScene.reset();
	ScreenLightingNormalTexture = nullptr;
	SuspendFramePerformance();

	if (bBackBuffersChanged && CheckRenderResult(CommandAllocator->Reset(), "Reset allocator (stop Play resize)") &&
		CheckRenderResult(GraphicsCommandList->Reset(CommandAllocator.Get(), nullptr), "Reset command list (stop Play resize)"))
	{
		World->GetCamera()->OnResize(BackBufferWidth, BackBufferHeight);
		MeshManage->OnResize(BackBufferWidth, BackBufferHeight);
		if (CheckRenderResult(GraphicsCommandList->Close(), "Close command list (stop Play resize)"))
		{
			ID3D12CommandList* CommandList[] = { GraphicsCommandList.Get() };
			CommandQueue->ExecuteCommandLists(_countof(CommandList), CommandList);
			WaitForGPUCommands();
		}
	}
	// GPU errors after the exchange post a quit message. Ownership has already
	// returned to the editor, even when no later frame can use its resources.
	return true;
}
#endif

void CDirectXRenderingEngine::UpdateCalculations(float DeltaTime, const FViewportInfo& ViewportInfo)
{
	if (!bRenderFailed)
	{
		SceneViewport = ViewportInfo;
		MeshManage->UpdateCalculations(DeltaTime, ViewportInfo);
	}
}

void CDirectXRenderingEngine::Tick(float DeltaTime)
{
	const auto CpuStart = std::chrono::steady_clock::now();
	if (bRenderFailed || !CheckRenderResult(CommandAllocator->Reset(), "CommandAllocator::Reset (frame)"))
	{
		return;
	}

	const bool bLightingBaseline = !LightingBaselineOutputDirectory.empty();
	const bool bRecordTime = bLightingBaseline && LightingBaselineFrame >= LightingBaselineWarmupFrames;
	const bool bLastSample = bLightingBaseline && LightingBaselineFrame + 1 == LightingBaselineTotalFrames;
	const UINT Query = bRecordTime ? 2 * (LightingBaselineFrame - LightingBaselineWarmupFrames) : 0;
	auto* Pipeline = MeshManage->GetRenderingPipeline();
	auto* TimestampHeap = bLightingBaseline
		? (bRecordTime ? LightingBaselineQueries.Get() : nullptr) : FrameTimestampQueries.Get();
	if (!CheckRenderResult(Pipeline->PreDraw(DeltaTime, TimestampHeap, Query, bEditorRenderingEnabled && !bLightingBaseline),
		"GraphicsCommandList::Reset (frame)"))
	{
		return;
	}

	StartSetMainViewportRenderTarget();

#if EDITOR_ENGINE
	const bool bDrawEditorLayers = bEditorRenderingEnabled && !PlayEditorScene;
	const auto SelectionLayer = bDrawEditorLayers ? Pipeline->GetRenderLayer()->FindByRenderLayer(RENDERLAYER_SELECT) : nullptr;
	const bool bDrawSelectionOutline = SelectionLayer && SelectionLayer->HasRenderObjects() && GetDXGISampleCount() == 1;
#else
	constexpr bool bDrawEditorLayers = false;
	constexpr bool bDrawSelectionOutline = false;
#endif
	if (bLightingBaseline || !bDrawEditorLayers)
	{
		Pipeline->DrawScene(DeltaTime, bDrawEditorLayers);
	}
	else
	{
		MeshManage->Draw(DeltaTime);
	}
	MeshManage->PostDraw(DeltaTime);

	if (bLightingBaseline)
	{
		ComposeSceneColor(LightingBaselineExposureEV, bDrawSelectionOutline);
		if (bRecordTime)
		{
			GraphicsCommandList->EndQuery(LightingBaselineQueries.Get(), D3D12_QUERY_TYPE_TIMESTAMP, Query + 1);
		}
		if (bLastSample)
		{
			RecordLightingBaselineReadback();
		}
	}
#if EDITOR_ENGINE
	else if (bEditorRenderingEnabled)
	{
		const auto RecordMarker = [&](EFrameGpuMarker Marker)
		{
			if (TimestampHeap)
			{
				GraphicsCommandList->EndQuery(TimestampHeap, D3D12_QUERY_TYPE_TIMESTAMP, static_cast<UINT>(Marker));
			}
		};
		RecordMarker(EFrameGpuMarker::ToneMapStart);
		ComposeSceneColor(0.f, bDrawSelectionOutline);
		RecordMarker(EFrameGpuMarker::SceneEnd);
		EditorPipeline.Draw(DeltaTime, GetCurrentSwapBufferView());
		RecordMarker(EFrameGpuMarker::EditorEnd);
		if (TimestampHeap)
		{
			GraphicsCommandList->ResolveQueryData(TimestampHeap, D3D12_QUERY_TYPE_TIMESTAMP,
				0, FrameTimestampCount, FrameTimestampReadback.Get(), 0);
		}
	}
#endif
	else
	{
		ComposeSceneColor();
	}
	EndSetMainViewportRenderTarget();

	if (!CheckRenderResult(GraphicsCommandList->Close(), "GraphicsCommandList::Close (frame)"))
	{
		return;
	}

	ID3D12CommandList* CommandList[] = { GraphicsCommandList.Get() };
	CommandQueue->ExecuteCommandLists(_countof(CommandList), CommandList);
	if (bLightingBaseline)
	{
		// Baseline rendering uses the hidden window's buffer without presenting it.
		if (WaitForGPUCommands())
		{
			++LightingBaselineFrame;
			if (bLastSample)
			{
				LightingBaselineResult = WriteLightingBaselineResults() ? 0 : 1;
			}
		}
		return;
	}

	// CPU 统计渲染命令录制和提交，截止于 Present 和已有的 GPU 等待之前。
	const double CpuRenderMilliseconds = std::chrono::duration<double, std::milli>(
		std::chrono::steady_clock::now() - CpuStart).count();
	const HRESULT PresentResult = SwapChain->Present(0, 0);
	// 当前复用同一个命令分配器，读取时间戳可使用原有的帧末 Fence。
	if (!CheckRenderResult(PresentResult, "SwapChain::Present") || !WaitForGPUCommands())
	{
		return;
	}
	if (!bEditorRenderingEnabled && !bGameFrameReported &&
		(PresentResult == S_OK || PresentResult == DXGI_STATUS_OCCLUDED))
	{
		bGameFrameReported = true;
		const auto& Viewport = World->GetCamera()->ViewportInfo;
		Engine_Log("Game first frame rendered: client %d x %d, viewport %.0f x %.0f at (%.0f, %.0f); present %s.",
			BackBufferWidth, BackBufferHeight, Viewport.Width, Viewport.Height, Viewport.TopLeftX, Viewport.TopLeftY,
			PresentResult == S_OK ? "succeeded" : "occluded");
	}
	if (PresentResult == DXGI_STATUS_OCCLUDED)
	{
		SuspendFramePerformance();
	}
	else if (bEditorRenderingEnabled && PresentResult == S_OK)
	{
		const auto& DrawStatistics = Pipeline->GetSceneDrawStatistics();
		// Include scene lighting and tone mapping fullscreen triangles. Editor UI is counted separately.
		const UINT FullscreenDraws = Pipeline->HasDrawnDeferredLighting() ? 2 : 1;
		FramePerformance.SceneDrawCalls = DrawStatistics.DrawCalls + FullscreenDraws;
		FramePerformance.SceneTriangles = DrawStatistics.Triangles + FullscreenDraws;
		UpdateFramePerformance(CpuRenderMilliseconds);
	}
}

void CDirectXRenderingEngine::OnResize(int InWidth, int InHeight)
{
	if (bRenderFailed || !LightingBaselineOutputDirectory.empty() || InWidth < 2 || InHeight < 2)
	{
		return;
	}
	if (InWidth == BackBufferWidth && InHeight == BackBufferHeight)
	{
		return;
	}

	if (ResizeBackBuffers(InWidth, InHeight))
	{
		Engine_Log("Viewport resized to %d x %d.", InWidth, InHeight);
	}
}

void CDirectXRenderingEngine::EnableLightingBaseline(const std::filesystem::path& OutputDirectory)
{
	LightingBaselineOutputDirectory = OutputDirectory;
}

int CDirectXRenderingEngine::GetLightingBaselineResult() const
{
	return bRenderFailed ? 1 : LightingBaselineResult;
}

void CDirectXRenderingEngine::InitializeFrameTiming()
{
	D3D12_QUERY_HEAP_DESC QueryDesc = {};
	QueryDesc.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
	QueryDesc.Count = FrameTimestampCount;
	const CD3DX12_HEAP_PROPERTIES Heap(D3D12_HEAP_TYPE_READBACK);
	const auto ReadbackDesc = CD3DX12_RESOURCE_DESC::Buffer(FrameTimestampBytes);
	if (FAILED(CommandQueue->GetTimestampFrequency(&FrameTimestampFrequency)) || FrameTimestampFrequency == 0 ||
		FAILED(D3dDevice->CreateQueryHeap(&QueryDesc, IID_PPV_ARGS(&FrameTimestampQueries))) ||
		FAILED(D3dDevice->CreateCommittedResource(&Heap, D3D12_HEAP_FLAG_NONE, &ReadbackDesc,
			D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&FrameTimestampReadback))))
	{
		FrameTimestampQueries.Reset();
		FrameTimestampReadback.Reset();
		Engine_Log_Warning("Editor GPU scene timing is unavailable.");
	}
}

void CDirectXRenderingEngine::SuspendFramePerformance()
{
	LastPresentedFrameTime = {};
	FramePerformance.FramesPerSecond = 0.0;
	FramePerformance.P95FrameMilliseconds = 0.0;
}

void CDirectXRenderingEngine::UpdateFramePerformance(double CpuRenderMilliseconds)
{
	FramePerformance.CpuRenderMilliseconds = CpuRenderMilliseconds;
	const auto Now = std::chrono::steady_clock::now();
	UpdateFrameRate(Now);
	UpdateGpuTiming();
	UpdateVideoMemory(Now);
}

void CDirectXRenderingEngine::UpdateFrameRate(std::chrono::steady_clock::time_point Now)
{
	if (LastPresentedFrameTime == std::chrono::steady_clock::time_point{})
	{
		// 首帧及窗口从最小化或遮挡恢复后的首帧只是统计起点。
		LastPresentedFrameTime = Now;
		FrameRateWindowStart = Now;
		PresentedFrames = 0;
		FrameDurationSampleCount = 0;
		FrameDurationSampleIndex = 0;
		FramePerformance.FramesPerSecond = 0.0;
		FramePerformance.P95FrameMilliseconds = 0.0;
		return;
	}
	const auto FrameDuration = Now - LastPresentedFrameTime;
	LastPresentedFrameTime = Now;
	FrameDurationsMilliseconds[FrameDurationSampleIndex] = std::chrono::duration<double, std::milli>(FrameDuration).count();
	FrameDurationSampleIndex = (FrameDurationSampleIndex + 1) % FrameDurationsMilliseconds.size();
	FrameDurationSampleCount = (std::min)(FrameDurationSampleCount + 1, FrameDurationsMilliseconds.size());

	++PresentedFrames;
	const double WindowSeconds = std::chrono::duration<double>(Now - FrameRateWindowStart).count();
	if (WindowSeconds >= FrameRateWindowSeconds)
	{
		FramePerformance.FramesPerSecond = PresentedFrames / WindowSeconds;
		FrameRateWindowStart = Now;
		PresentedFrames = 0;

		// P95 使用最近样本的最近秩，有效样本不足 120 个时仍可计算。
		auto Samples = FrameDurationsMilliseconds;
		const size_t P95Index = (95 * FrameDurationSampleCount + 99) / 100 - 1;
		std::nth_element(Samples.begin(), Samples.begin() + P95Index, Samples.begin() + FrameDurationSampleCount);
		FramePerformance.P95FrameMilliseconds = Samples[P95Index];
	}
}

void CDirectXRenderingEngine::UpdateGpuTiming()
{
	FramePerformance.bGpuTimingAvailable = false;
	if (!FrameTimestampReadback)
	{
		return;
	}
	void* TimestampBytes = nullptr;
	const D3D12_RANGE ReadRange{ 0, FrameTimestampBytes };
	const HRESULT Result = FrameTimestampReadback->Map(0, &ReadRange, &TimestampBytes);
	if (FAILED(Result))
	{
		FrameTimestampQueries.Reset();
		FrameTimestampReadback.Reset();
		Engine_Log_Warning("Editor GPU scene timing readback failed (HRESULT 0x%08X).", static_cast<UINT>(Result));
		return;
	}
	std::array<UINT64, FrameTimestampCount> Timestamps;
	std::copy_n(static_cast<const UINT64*>(TimestampBytes), Timestamps.size(), Timestamps.begin());
	const D3D12_RANGE NoCpuWrites{ 0, 0 };
	FrameTimestampReadback->Unmap(0, &NoCpuWrites);
	if (!std::is_sorted(Timestamps.begin(), Timestamps.end()) || Timestamps.front() == Timestamps.back())
	{
		return;
	}

	const auto ElapsedMilliseconds = [&](EFrameGpuMarker Start, EFrameGpuMarker End)
	{
		return static_cast<double>(Timestamps[static_cast<UINT>(End)] - Timestamps[static_cast<UINT>(Start)]) *
			1000.0 / static_cast<double>(FrameTimestampFrequency);
	};
	FramePerformance.GpuPreparationMilliseconds = ElapsedMilliseconds(EFrameGpuMarker::SceneStart, EFrameGpuMarker::ShadowsStart);
	FramePerformance.GpuShadowsMilliseconds = ElapsedMilliseconds(EFrameGpuMarker::ShadowsStart, EFrameGpuMarker::ReflectionsStart);
	FramePerformance.GpuReflectionsMilliseconds = ElapsedMilliseconds(EFrameGpuMarker::ReflectionsStart, EFrameGpuMarker::MainSceneStart);
	FramePerformance.GpuMainSceneMilliseconds = ElapsedMilliseconds(EFrameGpuMarker::MainSceneStart, EFrameGpuMarker::ToneMapStart);
	FramePerformance.GpuToneMapMilliseconds = ElapsedMilliseconds(EFrameGpuMarker::ToneMapStart, EFrameGpuMarker::SceneEnd);
	FramePerformance.GpuEditorMilliseconds = ElapsedMilliseconds(EFrameGpuMarker::SceneEnd, EFrameGpuMarker::EditorEnd);
	FramePerformance.GpuSceneMilliseconds = ElapsedMilliseconds(EFrameGpuMarker::SceneStart, EFrameGpuMarker::SceneEnd);
	FramePerformance.bGpuTimingAvailable = true;
}

void CDirectXRenderingEngine::UpdateVideoMemory(std::chrono::steady_clock::time_point Now)
{
	if (!VideoMemoryAdapter || Now < NextVideoMemorySampleTime)
	{
		return;
	}
	NextVideoMemorySampleTime = Now + VideoMemorySampleInterval;

	DXGI_QUERY_VIDEO_MEMORY_INFO MemoryInfo{};
	const HRESULT Result = VideoMemoryAdapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &MemoryInfo);
	FramePerformance.bVideoMemoryAvailable = SUCCEEDED(Result) && MemoryInfo.Budget != 0;
	FramePerformance.LocalVideoMemoryUsageBytes = MemoryInfo.CurrentUsage;
	FramePerformance.LocalVideoMemoryBudgetBytes = MemoryInfo.Budget;
}

bool CDirectXRenderingEngine::InitializeLightingBaseline()
{
	D3D12_QUERY_HEAP_DESC QueryDesc = {};
	QueryDesc.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
	QueryDesc.Count = LightingBaselineQueryCount;
	if (!CheckRenderResult(CommandQueue->GetTimestampFrequency(&LightingBaselineTimestampFrequency), "Get baseline timestamp frequency") ||
		!CheckRenderResult(LightingBaselineTimestampFrequency ? S_OK : E_FAIL, "Validate baseline timestamp frequency") ||
		!CheckRenderResult(D3dDevice->CreateQueryHeap(&QueryDesc, IID_PPV_ARGS(&LightingBaselineQueries)), "Create baseline timestamp heap"))
	{
		return false;
	}

	const auto BackBufferDesc = GetCurrentSwapBuff()->GetDesc();
	if (!CheckRenderResult(BackBufferDesc.Format == DXGI_FORMAT_R8G8B8A8_UNORM && BackBufferDesc.SampleDesc.Count == 1
		? S_OK : E_FAIL, "Validate baseline back buffer format"))
	{
		return false;
	}
	D3dDevice->GetCopyableFootprints(&BackBufferDesc, 0, 1, 0, &LightingBaselineImageFootprint, nullptr, nullptr,
		&LightingBaselineImageBytes);

	const CD3DX12_HEAP_PROPERTIES Heap(D3D12_HEAP_TYPE_READBACK);
	const auto TimestampDesc = CD3DX12_RESOURCE_DESC::Buffer(LightingBaselineTimestampBytes);
	const auto ImageDesc = CD3DX12_RESOURCE_DESC::Buffer(LightingBaselineImageBytes);
	return CheckRenderResult(D3dDevice->CreateCommittedResource(&Heap, D3D12_HEAP_FLAG_NONE, &TimestampDesc,
		D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&LightingBaselineTimestamps)), "Create baseline timestamp readback") &&
		CheckRenderResult(D3dDevice->CreateCommittedResource(&Heap, D3D12_HEAP_FLAG_NONE, &ImageDesc,
			D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&LightingBaselineImage)), "Create baseline image readback");
}

void CDirectXRenderingEngine::RecordLightingBaselineReadback()
{
	GraphicsCommandList->ResolveQueryData(LightingBaselineQueries.Get(), D3D12_QUERY_TYPE_TIMESTAMP,
		0, LightingBaselineQueryCount, LightingBaselineTimestamps.Get(), 0);

	auto* BackBuffer = GetCurrentSwapBuff();
	const auto ToCopySource = CD3DX12_RESOURCE_BARRIER::Transition(BackBuffer,
		D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
	GraphicsCommandList->ResourceBarrier(1, &ToCopySource);
	const CD3DX12_TEXTURE_COPY_LOCATION Source(BackBuffer, 0);
	const CD3DX12_TEXTURE_COPY_LOCATION Destination(LightingBaselineImage.Get(), LightingBaselineImageFootprint);
	GraphicsCommandList->CopyTextureRegion(&Destination, 0, 0, 0, &Source, nullptr);
	const auto ToRenderTarget = CD3DX12_RESOURCE_BARRIER::Transition(BackBuffer,
		D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
	GraphicsCommandList->ResourceBarrier(1, &ToRenderTarget);
}

bool CDirectXRenderingEngine::WriteLightingBaselineResults()
{
	void* TimestampBytes = nullptr;
	const D3D12_RANGE TimestampRange{ 0, LightingBaselineTimestampBytes };
	const D3D12_RANGE NoCpuWrites{ 0, 0 };
	if (!CheckRenderResult(LightingBaselineTimestamps->Map(0, &TimestampRange, &TimestampBytes), "Map baseline timestamps"))
	{
		return false;
	}

	std::array<double, LightingBaselineSampleFrames> Samples{};
	const auto* Timestamps = static_cast<const UINT64*>(TimestampBytes);
	bool bTimeSamplesValid = true;
	for (UINT Index = 0; Index < LightingBaselineSampleFrames; ++Index)
	{
		const UINT64 Start = Timestamps[2 * Index];
		const UINT64 Finish = Timestamps[2 * Index + 1];
		if (Finish <= Start)
		{
			bTimeSamplesValid = false;
			break;
		}
		Samples[Index] = static_cast<double>(Finish - Start) * 1000.0 / static_cast<double>(LightingBaselineTimestampFrequency);
	}
	LightingBaselineTimestamps->Unmap(0, &NoCpuWrites);
	if (!CheckRenderResult(bTimeSamplesValid ? S_OK : E_FAIL, "Validate baseline timestamps"))
	{
		return false;
	}

	DXGI_ADAPTER_DESC1 AdapterDesc{};
	ComPtr<IDXGIAdapter1> Adapter;
	if (!CheckRenderResult(DXGIFactory->EnumAdapterByLuid(D3dDevice->GetAdapterLuid(), IID_PPV_ARGS(&Adapter)),
		"Get baseline GPU adapter") ||
		!CheckRenderResult(Adapter->GetDesc1(&AdapterDesc), "Get baseline GPU description"))
	{
		return false;
	}
	char AdapterDescription[512]{};
	if (!WideCharToMultiByte(CP_UTF8, 0, AdapterDesc.Description, -1, AdapterDescription, sizeof(AdapterDescription), nullptr, nullptr))
	{
		return CheckRenderResult(HRESULT_FROM_WIN32(GetLastError()), "Convert baseline GPU description");
	}

	void* ImageBytes = nullptr;
	const D3D12_RANGE ImageRange{ 0, static_cast<SIZE_T>(LightingBaselineImageBytes) };
	if (!CheckRenderResult(LightingBaselineImage->Map(0, &ImageRange, &ImageBytes), "Map baseline image"))
	{
		return false;
	}
	const auto& Footprint = LightingBaselineImageFootprint.Footprint;
	const auto* ImagePixels = static_cast<const BYTE*>(ImageBytes) + LightingBaselineImageFootprint.Offset;
	const HRESULT ScreenshotResult = WriteLightingBaselinePng(LightingBaselineOutputDirectory / "scene.png",
		Footprint.Width, Footprint.Height, ImagePixels, Footprint.RowPitch);
	LightingBaselineImage->Unmap(0, &NoCpuWrites);
	if (!CheckRenderResult(ScreenshotResult, "Write baseline scene.png"))
	{
		return false;
	}

	std::ofstream Csv(LightingBaselineOutputDirectory / "gpu-frame-times.csv");
	Csv.imbue(std::locale::classic());
	Csv << "sample,gpu_ms\n" << std::fixed << std::setprecision(6);
	for (UINT Index = 0; Index < LightingBaselineSampleFrames; ++Index)
	{
		Csv << Index + 1 << ',' << Samples[Index] << '\n';
	}
	Csv.close();
	if (!CheckRenderResult(Csv ? S_OK : E_FAIL, "Write baseline gpu-frame-times.csv"))
	{
		return false;
	}

	std::sort(Samples.begin(), Samples.end());
	const double Median = (Samples[Samples.size() / 2 - 1] + Samples[Samples.size() / 2]) * 0.5;
	const size_t P95Index = (Samples.size() * 95 + 99) / 100 - 1;
	// Publish summary.txt last, after both capture files have been written successfully.
	const auto SummaryPath = LightingBaselineOutputDirectory / "summary.tmp";
	std::ofstream Summary(SummaryPath);
	Summary.imbue(std::locale::classic());
	const auto* RenderingPipeline = MeshManage->GetRenderingPipeline();
	Summary << std::fixed << std::setprecision(6)
		<< "width=" << Footprint.Width << "\nheight=" << Footprint.Height
		<< "\nexposure_ev=" << LightingBaselineExposureEV
		<< "\nrender_pipeline=" << (RenderingPipeline->HasDrawnDeferredLighting() ? "deferred" : "forward")
		<< "\ndeferred_draw_calls=" << RenderingPipeline->GetRenderLayer()->GetDeferredGeometryDrawCalls()
		<< "\nssao=" << (FEngineRenderConfig::GetRenderConfig()->bEnableSSAO ? "on" : "off")
		<< "\nssr=" << (FEngineRenderConfig::GetRenderConfig()->bEnableScreenSpaceReflections ? "on" : "off")
		<< "\nssgi=" << (FEngineRenderConfig::GetRenderConfig()->bEnableScreenSpaceIndirectLighting ? "on" : "off")
		<< "\nindoor_bounce_requested=" << (FEngineRenderConfig::GetRenderConfig()->bEnableIndoorBounce ? "on" : "off")
		<< "\nadapter=" << AdapterDescription
		<< "\nadapter_vendor_id=" << AdapterDesc.VendorId << "\nadapter_device_id=" << AdapterDesc.DeviceId
		<< "\nadapter_software=" << ((AdapterDesc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0)
		<< "\ntimestamp_hz=" << LightingBaselineTimestampFrequency
		<< "\nwarmup_frames=" << LightingBaselineWarmupFrames << "\nsample_frames=" << LightingBaselineSampleFrames
		<< "\nmedian_gpu_ms=" << Median << "\np95_gpu_ms=" << Samples[P95Index]
		<< "\nmin_gpu_ms=" << Samples.front() << "\nmax_gpu_ms=" << Samples.back() << '\n';
	Summary.close();
	if (!CheckRenderResult(Summary ? S_OK : E_FAIL, "Write baseline summary"))
	{
		return false;
	}
	std::error_code Error;
	std::filesystem::rename(SummaryPath, LightingBaselineOutputDirectory / "summary.txt", Error);
	return CheckRenderResult(Error ? E_FAIL : S_OK, "Publish baseline summary.txt");
}

bool CDirectXRenderingEngine::ResizeBackBuffers(int Width, int Height)
{
	// guoyu:等待 GPU 用完旧缓冲区，再释放旧资源并重建交换链后缓冲区和深度缓冲区。
	if (!WaitForGPUCommands())
	{
		return false;
	}
#if EDITOR_ENGINE
	if (PlayEditorScene)
	{
		PlayEditorScene->bBackBuffersChanged = true;
	}
#endif

	for (auto& Buffer : SwapChainBuffer)
	{
		Buffer.Reset();
	}
	DepthStencilBuffer.Reset();
	ScreenLightingNormalTexture = nullptr;

	if (!CheckRenderResult(SwapChain->ResizeBuffers(
		static_cast<UINT>(SwapChainBuffer.size()), Width, Height, BackBufferFormat,
		DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH), "SwapChain::ResizeBuffers"))
	{
		return false;
	}

	RTVDescriptorSize = D3dDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	CD3DX12_CPU_DESCRIPTOR_HANDLE HeapHandle(RTVHeap->GetCPUDescriptorHandleForHeapStart());
	for (UINT Index = 0; Index < SwapChainBuffer.size(); ++Index)
	{
		if (!CheckRenderResult(SwapChain->GetBuffer(Index, IID_PPV_ARGS(&SwapChainBuffer[Index])), "SwapChain::GetBuffer"))
		{
			return false;
		}
		D3dDevice->CreateRenderTargetView(SwapChainBuffer[Index].Get(), nullptr, HeapHandle);
		HeapHandle.Offset(1, RTVDescriptorSize);
	}

	D3D12_RESOURCE_DESC ResourceDesc = {};
	ResourceDesc.Width = Width;
	ResourceDesc.Height = Height;
	ResourceDesc.MipLevels = 1;
	ResourceDesc.DepthOrArraySize = 1;
	ResourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	ResourceDesc.SampleDesc.Count = GetDXGISampleCount();
	ResourceDesc.SampleDesc.Quality = GetDXGISampleQuality();
	ResourceDesc.Format = DXGI_FORMAT_R24G8_TYPELESS;
	ResourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
	ResourceDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;

	D3D12_CLEAR_VALUE ClearValue = {};
	ClearValue.DepthStencil.Depth = 1.f;
	ClearValue.Format = DepthStencilFormat;

	CD3DX12_HEAP_PROPERTIES HeapProperties(D3D12_HEAP_TYPE_DEFAULT);
	if (!CheckRenderResult(D3dDevice->CreateCommittedResource(
		&HeapProperties, D3D12_HEAP_FLAG_NONE, &ResourceDesc,
		D3D12_RESOURCE_STATE_COMMON, &ClearValue, IID_PPV_ARGS(&DepthStencilBuffer)),
		"Device::CreateCommittedResource (depth buffer)"))
	{
		return false;
	}

	D3D12_DEPTH_STENCIL_VIEW_DESC DSVDesc = {};
	DSVDesc.Format = DepthStencilFormat;
	DSVDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
	D3dDevice->CreateDepthStencilView(DepthStencilBuffer.Get(), &DSVDesc, DSVHeap->GetCPUDescriptorHandleForHeapStart());

	if (!ResizeSceneColor(Width, Height))
	{
		return false;
	}

	if (!CheckRenderResult(CommandAllocator->Reset(), "CommandAllocator::Reset (resize)") ||
		!CheckRenderResult(GraphicsCommandList->Reset(CommandAllocator.Get(), nullptr), "GraphicsCommandList::Reset (resize)"))
	{
		return false;
	}

	const auto Barrier = CD3DX12_RESOURCE_BARRIER::Transition(
		DepthStencilBuffer.Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_DEPTH_WRITE);
	GraphicsCommandList->ResourceBarrier(1, &Barrier);

	if (World && World->GetCamera())
	{
		World->GetCamera()->OnResize(Width, Height);
		// Resizing SSAO records texture uploads on this command list.
		MeshManage->OnResize(Width, Height);
	}

	// guoyu:深度资源状态转换和可能触发的 SSAO 上传共用本次调整尺寸的命令列表，一起提交。
	if (!CheckRenderResult(GraphicsCommandList->Close(), "GraphicsCommandList::Close (resize)"))
	{
		return false;
	}

	ID3D12CommandList* CommandList[] = { GraphicsCommandList.Get() };
	CommandQueue->ExecuteCommandLists(_countof(CommandList), CommandList);
	if (!WaitForGPUCommands())
	{
		return false;
	}

	BackBufferWidth = Width;
	BackBufferHeight = Height;
	return true;
}

bool CDirectXRenderingEngine::BuildToneMapPipeline()
{
	D3D12_DESCRIPTOR_HEAP_DESC RTVDesc = {};
	RTVDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
	RTVDesc.NumDescriptors = 1;
	D3D12_DESCRIPTOR_HEAP_DESC SRVDesc = {};
	SRVDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
	SRVDesc.NumDescriptors = GameplayHudSrvIndex + 1;
	SRVDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
	if (!CheckRenderResult(D3dDevice->CreateDescriptorHeap(&RTVDesc, IID_PPV_ARGS(&SceneColorRTVHeap)),
		"Device::CreateDescriptorHeap (scene color RTV)") ||
		!CheckRenderResult(D3dDevice->CreateDescriptorHeap(&SRVDesc, IID_PPV_ARGS(&SceneColorSRVHeap)),
			"Device::CreateDescriptorHeap (tone map SRV)"))
	{
		return false;
	}

	D3D12_SHADER_RESOURCE_VIEW_DESC NullView{};
	NullView.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	NullView.Format = FGameplayHudRenderer::TextureFormat;
	NullView.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	NullView.Texture2D.MipLevels = 1;
	const UINT DescriptorStride = D3dDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	const CD3DX12_CPU_DESCRIPTOR_HANDLE HudView(SceneColorSRVHeap->GetCPUDescriptorHandleForHeapStart(),
		GameplayHudSrvIndex, DescriptorStride);
	D3dDevice->CreateShaderResourceView(nullptr, &NullView, HudView);
#if !EDITOR_ENGINE
	// Keep the unused editor stencil slot initialized on resource binding tier 1.
	const CD3DX12_CPU_DESCRIPTOR_HANDLE StencilView(SceneColorSRVHeap->GetCPUDescriptorHandleForHeapStart(), 3, DescriptorStride);
	D3dDevice->CreateShaderResourceView(nullptr, &NullView, StencilView);
#endif

	CD3DX12_DESCRIPTOR_RANGE SceneColorRange;
	SceneColorRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, SRVDesc.NumDescriptors, 0);
	CD3DX12_ROOT_PARAMETER Parameters[3];
	Parameters[0].InitAsDescriptorTable(1, &SceneColorRange, D3D12_SHADER_VISIBILITY_PIXEL);
	Parameters[1].InitAsConstants(5, 0, 0, D3D12_SHADER_VISIBILITY_PIXEL);
	Parameters[2].InitAsConstants(sizeof(FScreenLightingConstants) / sizeof(UINT), 1, 0, D3D12_SHADER_VISIBILITY_PIXEL);
	// guoyu:钳制画面边缘的抗锯齿采样，避免读到屏幕另一侧的颜色。
	CD3DX12_STATIC_SAMPLER_DESC SceneSampler(0, D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT,
		D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
	SceneSampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	const CD3DX12_ROOT_SIGNATURE_DESC RootDesc(_countof(Parameters), Parameters, 1, &SceneSampler);
	ComPtr<ID3DBlob> SerializedRoot;
	if (!CheckRenderResult(D3D12SerializeRootSignature(&RootDesc, D3D_ROOT_SIGNATURE_VERSION_1,
		&SerializedRoot, nullptr), "D3D12SerializeRootSignature (tone map)") ||
		!CheckRenderResult(D3dDevice->CreateRootSignature(0, SerializedRoot->GetBufferPointer(),
			SerializedRoot->GetBufferSize(), IID_PPV_ARGS(&ToneMapRootSignature)),
			"Device::CreateRootSignature (tone map)"))
	{
		return false;
	}

	const wstring ShaderPath = FEnginePathHelper::GetEngineShadersPath() + L"/ToneMap.hlsl";
	FShader VertexShader;
	if (!CheckRenderResult(VertexShader.CompileShaders(ShaderPath, "VertexShaderMain", "vs_5_1"),
		"Compile tone map vertex shader"))
	{
		return false;
	}

	D3D12_GRAPHICS_PIPELINE_STATE_DESC Desc = {};
	Desc.pRootSignature = ToneMapRootSignature.Get();
	Desc.VS = { VertexShader.GetBufferPointer(), VertexShader.GetBufferSize() };
	Desc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	Desc.SampleMask = UINT_MAX;
	Desc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
	Desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	Desc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
	Desc.DepthStencilState.DepthEnable = FALSE;
	Desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
	Desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	Desc.NumRenderTargets = 1;
	Desc.RTVFormats[0] = BackBufferFormat;
	Desc.SampleDesc.Count = 1;
	const auto BuildVariant = [&](const char* Entry, const D3D_SHADER_MACRO* Macros,
		ComPtr<ID3D12PipelineState>& Pipeline, const char* Operation)
	{
		FShader PixelShader;
		if (!CheckRenderResult(PixelShader.CompileShaders(ShaderPath, Entry, "ps_5_1", Macros), Operation))
		{
			return false;
		}
		Desc.PS = { PixelShader.GetBufferPointer(), PixelShader.GetBufferSize() };
		return CheckRenderResult(D3dDevice->CreateGraphicsPipelineState(&Desc, IID_PPV_ARGS(&Pipeline)), Operation);
	};
	const D3D_SHADER_MACRO HudMacros[] = { {"RUNTIME_GAMEPLAY_HUD", "1"}, {nullptr, nullptr} };
	const D3D_SHADER_MACRO ScreenReflectionMacros[] = {
		{"RUNTIME_GAMEPLAY_HUD", "1"}, {"SCREEN_SPACE_REFLECTIONS", "1"}, {nullptr, nullptr}
	};
	if (!BuildVariant("PixelShaderAntiAlias", HudMacros, ToneMapPipeline, "Build tone map pipeline") ||
		!BuildVariant("PixelShaderScreenReflections", ScreenReflectionMacros, ScreenLightingPipeline,
			"Build screen-space lighting pipeline"))
	{
		return false;
	}

#if EDITOR_ENGINE
	const D3D_SHADER_MACRO OutlineMacros[] = {
		{"RUNTIME_GAMEPLAY_HUD", "1"}, {"EDITOR_SELECTION_OUTLINE", "1"}, {nullptr, nullptr}
	};
	const D3D_SHADER_MACRO ScreenReflectionOutlineMacros[] = {
		{"RUNTIME_GAMEPLAY_HUD", "1"},
		{"SCREEN_SPACE_REFLECTIONS", "1"},
		{"EDITOR_SELECTION_OUTLINE", "1"},
		{nullptr, nullptr}
	};
	return BuildVariant("PixelShaderAntiAlias", OutlineMacros, ToneMapOutlinePipeline, "Build tone map with selection outline") &&
		BuildVariant("PixelShaderScreenReflections", ScreenReflectionOutlineMacros, ScreenLightingOutlinePipeline,
			"Build screen-space lighting with selection outline");
#else
	return true;
#endif
}

bool CDirectXRenderingEngine::ResizeSceneColor(int Width, int Height)
{
	const auto Desc = CD3DX12_RESOURCE_DESC::Tex2D(SceneColorFormat, Width, Height, 1, 1, 1, 0,
		D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
	const CD3DX12_HEAP_PROPERTIES Heap(D3D12_HEAP_TYPE_DEFAULT);
	const CD3DX12_CLEAR_VALUE ClearValue(SceneColorFormat, DirectX::Colors::Black);
	ComPtr<ID3D12Resource> NewSceneColor;
	if (!CheckRenderResult(D3dDevice->CreateCommittedResource(&Heap, D3D12_HEAP_FLAG_NONE, &Desc,
		D3D12_RESOURCE_STATE_RENDER_TARGET, &ClearValue, IID_PPV_ARGS(&NewSceneColor)),
		"Device::CreateCommittedResource (scene color)"))
	{
		return false;
	}

	SceneColorBuffer = NewSceneColor;
	D3dDevice->CreateRenderTargetView(SceneColorBuffer.Get(), nullptr, SceneColorRTVHeap->GetCPUDescriptorHandleForHeapStart());
	D3D12_SHADER_RESOURCE_VIEW_DESC SRVDesc = {};
	SRVDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	SRVDesc.Format = SceneColorFormat;
	SRVDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	SRVDesc.Texture2D.MipLevels = 1;
	const UINT DescriptorStride = D3dDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	CD3DX12_CPU_DESCRIPTOR_HANDLE ShaderView(SceneColorSRVHeap->GetCPUDescriptorHandleForHeapStart());
	D3dDevice->CreateShaderResourceView(SceneColorBuffer.Get(), &SRVDesc, ShaderView);
	ShaderView.Offset(1, DescriptorStride);
	SRVDesc.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
	D3dDevice->CreateShaderResourceView(DepthStencilBuffer.Get(), &SRVDesc, ShaderView);
	ShaderView.Offset(1, DescriptorStride);
	SRVDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
	D3dDevice->CreateShaderResourceView(nullptr, &SRVDesc, ShaderView);
#if EDITOR_ENGINE
	ShaderView.Offset(1, DescriptorStride);
	SRVDesc.Format = DXGI_FORMAT_X24_TYPELESS_G8_UINT;
	SRVDesc.Texture2D.PlaneSlice = 1;
	D3dDevice->CreateShaderResourceView(GetDXGISampleCount() == 1 ? DepthStencilBuffer.Get() : nullptr, &SRVDesc, ShaderView);
#endif
	return true;
}

int CDirectXRenderingEngine::PreShutdown()
{


	Engine_Log("Engine post exit complete.");
	return 0;
}

int CDirectXRenderingEngine::Shutdown()
{
#if EDITOR_ENGINE
	EditorPipeline.Shutdown();
#endif

	Engine_Log("Engine exit complete.");
	return 0;
}

int CDirectXRenderingEngine::PostShutdown()
{
	FEngineRenderConfig::Destroy();

	Engine_Log("Engine post exit complete.");
	return 0;
}

void CDirectXRenderingEngine::StartSetMainViewportRenderTarget()
{
	GraphicsCommandList->RSSetViewports(1, &World->GetCamera()->ViewportInfo);
	GraphicsCommandList->RSSetScissorRects(1, &World->GetCamera()->ViewportScissorRect);

	const auto SceneColorView = SceneColorRTVHeap->GetCPUDescriptorHandleForHeapStart();
	const auto DepthStencilView = GetCurrentDepthStencilView();
	GraphicsCommandList->OMSetRenderTargets(1, &SceneColorView, true, &DepthStencilView);
}

void CDirectXRenderingEngine::ComposeSceneColor(float InExposureEV, bool bDrawSelectionOutline)
{
	ID3D12Resource* NormalTexture = nullptr;
	FScreenLightingConstants ScreenLighting{};
	const auto* Config = FEngineRenderConfig::GetRenderConfig();
	const UINT RequestedEffects = (Config->bEnableScreenSpaceReflections ? ScreenReflectionFlag : 0) |
		(Config->bEnableScreenSpaceIndirectLighting ? ScreenIndirectLightingFlag : 0);
	if (RequestedEffects != 0)
	{
		NormalTexture = MeshManage->GetRenderingPipeline()->GetNormalTexture();
		if (NormalTexture)
		{
			const D3D12_RESOURCE_DESC NormalDesc = NormalTexture->GetDesc();
			const XMMATRIX InverseProjection = XMMatrixInverse(nullptr, XMLoadFloat4x4(&SceneViewport.ProjectMatrix));
			if (!XMMatrixIsNaN(InverseProjection) && !XMMatrixIsInfinite(InverseProjection) &&
				NormalDesc.Width == static_cast<UINT64>(BackBufferWidth) &&
				NormalDesc.Height == static_cast<UINT>(BackBufferHeight) &&
				DepthStencilBuffer->GetDesc().SampleDesc.Count == 1)
			{
				ScreenLighting = { SceneViewport.ProjectMatrix, {}, SceneViewport.ViewMatrix, RequestedEffects };
				XMStoreFloat4x4(&ScreenLighting.InverseProjection, InverseProjection);
			}
		}
	}
	const bool bScreenLighting = ScreenLighting.Flags != 0;
	const bool bReadDepthStencil = bScreenLighting || bDrawSelectionOutline;

	// guoyu:场景以线性浮点格式完成混合，呈现前才做曝光和色调映射。
	const D3D12_RESOURCE_BARRIER Barriers[] = {
		CD3DX12_RESOURCE_BARRIER::Transition(SceneColorBuffer.Get(),
			D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE),
		CD3DX12_RESOURCE_BARRIER::Transition(GetCurrentSwapBuff(),
			D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET),
		CD3DX12_RESOURCE_BARRIER::Transition(DepthStencilBuffer.Get(),
			D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE)
	};
	GraphicsCommandList->ResourceBarrier(bReadDepthStencil ? 3 : 2, Barriers);

	if (bScreenLighting && ScreenLightingNormalTexture != NormalTexture)
	{
		// The render loop waits on the prior frame before reusing this descriptor heap.
		const UINT DescriptorStride = D3dDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
		const CD3DX12_CPU_DESCRIPTOR_HANDLE NormalView(SceneColorSRVHeap->GetCPUDescriptorHandleForHeapStart(), 2, DescriptorStride);
		D3D12_SHADER_RESOURCE_VIEW_DESC SRVDesc = {};
		SRVDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		SRVDesc.Format = NormalTexture->GetDesc().Format;
		SRVDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
		SRVDesc.Texture2D.MipLevels = 1;
		D3dDevice->CreateShaderResourceView(NormalTexture, &SRVDesc, NormalView);
		ScreenLightingNormalTexture = NormalTexture;
	}

	RECT HudBounds{};
	if (World && !World->GetGameplayHud().GetElements().empty()
#if EDITOR_ENGINE
		&& PlayEditorScene
#endif
	)
	{
		RECT HudViewport{ 0, 0, BackBufferWidth, BackBufferHeight };
#if EDITOR_ENGINE
		const auto* Editor = IDirectXDeviceInterfece{}.GetEditorEngine();
		RECT VisibleScene{};
		if (Editor && LightingBaselineOutputDirectory.empty() &&
			IntersectRect(&VisibleScene, &HudViewport, &Editor->GetSceneViewportRect()))
		{
			HudViewport = VisibleScene;
		}
#endif
		const UINT DescriptorStride = D3dDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
		const CD3DX12_CPU_DESCRIPTOR_HANDLE HudView(SceneColorSRVHeap->GetCPUDescriptorHandleForHeapStart(),
			GameplayHudSrvIndex, DescriptorStride);
		const HRESULT Result = GameplayHudRenderer.Prepare(World->GetGameplayHud(), *D3dDevice.Get(),
			*GraphicsCommandList.Get(), HudView, HudViewport);
		if (SUCCEEDED(Result))
		{
			HudBounds = GameplayHudRenderer.GetScreenBounds();
		}
		else if (Result != PreviousGameplayHudResult)
		{
			Engine_Log_Error("Game HUD could not render (0x%08lX).", static_cast<unsigned long>(Result));
		}
		PreviousGameplayHudResult = Result;
	}

	const D3D12_VIEWPORT Viewport = { 0.f, 0.f, static_cast<float>(BackBufferWidth),
		static_cast<float>(BackBufferHeight), 0.f, 1.f };
	const D3D12_RECT Scissor = { 0, 0, BackBufferWidth, BackBufferHeight };
	const auto SwapBufferView = GetCurrentSwapBufferView();
	GraphicsCommandList->RSSetViewports(1, &Viewport);
	GraphicsCommandList->RSSetScissorRects(1, &Scissor);
	GraphicsCommandList->OMSetRenderTargets(1, &SwapBufferView, true, nullptr);

	ID3D12DescriptorHeap* Heap = SceneColorSRVHeap.Get();
	GraphicsCommandList->SetDescriptorHeaps(1, &Heap);
	GraphicsCommandList->SetGraphicsRootSignature(ToneMapRootSignature.Get());
	GraphicsCommandList->SetGraphicsRootDescriptorTable(0, Heap->GetGPUDescriptorHandleForHeapStart());
	const float ExposureEV = std::isfinite(InExposureEV) ? std::clamp(InExposureEV, -16.f, 16.f) : 0.f;
	GraphicsCommandList->SetGraphicsRoot32BitConstants(1, 1, &ExposureEV, 0);
	GraphicsCommandList->SetGraphicsRoot32BitConstants(1, 4, &HudBounds, 1);
	if (bScreenLighting)
	{
		GraphicsCommandList->SetGraphicsRoot32BitConstants(2, sizeof(FScreenLightingConstants) / sizeof(UINT), &ScreenLighting, 0);
	}
	auto* CompositionPipeline = bScreenLighting ? ScreenLightingPipeline.Get() : ToneMapPipeline.Get();
#if EDITOR_ENGINE
	if (bDrawSelectionOutline)
	{
		CompositionPipeline = bScreenLighting ? ScreenLightingOutlinePipeline.Get() : ToneMapOutlinePipeline.Get();
	}
#endif
	GraphicsCommandList->SetPipelineState(CompositionPipeline);
	GraphicsCommandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	GraphicsCommandList->DrawInstanced(3, 1, 0, 0);

	const D3D12_RESOURCE_BARRIER Restore[] = {
		CD3DX12_RESOURCE_BARRIER::Transition(SceneColorBuffer.Get(),
			D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET),
		CD3DX12_RESOURCE_BARRIER::Transition(DepthStencilBuffer.Get(),
			D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE)
	};
	GraphicsCommandList->ResourceBarrier(bReadDepthStencil ? 2 : 1, Restore);
}

void CDirectXRenderingEngine::EndSetMainViewportRenderTarget()
{
	CD3DX12_RESOURCE_BARRIER ResourceBarrierPresentRenderTarget = CD3DX12_RESOURCE_BARRIER::Transition(GetCurrentSwapBuff(),
		D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
	GraphicsCommandList->ResourceBarrier(1, &ResourceBarrierPresentRenderTarget);
}

void CDirectXRenderingEngine::ClearMainSwapChainCanvas()
{
	GraphicsCommandList->ClearRenderTargetView(SceneColorRTVHeap->GetCPUDescriptorHandleForHeapStart(),
		DirectX::Colors::Black,
		0, nullptr);

	//清除深度模板缓冲区
	GraphicsCommandList->ClearDepthStencilView(GetCurrentDepthStencilView(),
		D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL,
		1.f, 0, 0, NULL);
}

ID3D12Resource* CDirectXRenderingEngine::GetCurrentSwapBuff() const
{
	// guoyu:后缓冲区索引以 DXGI 的当前值为准，渲染目标视图也使用同一索引。
	return SwapChainBuffer[SwapChain->GetCurrentBackBufferIndex()].Get();
}

D3D12_CPU_DESCRIPTOR_HANDLE CDirectXRenderingEngine::GetCurrentSwapBufferView() const
{
	return CD3DX12_CPU_DESCRIPTOR_HANDLE(
		RTVHeap->GetCPUDescriptorHandleForHeapStart(),
		SwapChain->GetCurrentBackBufferIndex(), RTVDescriptorSize);
}

D3D12_CPU_DESCRIPTOR_HANDLE CDirectXRenderingEngine::GetCurrentDepthStencilView() const
{
	return DSVHeap->GetCPUDescriptorHandleForHeapStart();
}

UINT CDirectXRenderingEngine::GetDXGISampleCount() const
{
	return bMSAA4XEnabled ? 4 : 1;;
}

UINT CDirectXRenderingEngine::GetDXGISampleQuality() const
{
	return bMSAA4XEnabled ? (M4XQualityLevels - 1) : 0;
}

bool CDirectXRenderingEngine::CheckRenderResult(HRESULT Result, const char* Operation)
{
	if (SUCCEEDED(Result))
	{
		return true;
	}

	// guoyu:记录失败操作和可用的设备移除原因，再向主循环发送退出码 1。
	Engine_Log_Error("%s failed (HRESULT 0x%08X).", Operation, static_cast<unsigned int>(Result));
	if (D3dDevice)
	{
		const HRESULT DeviceReason = D3dDevice->GetDeviceRemovedReason();
		if (FAILED(DeviceReason))
		{
			Engine_Log_Error("D3D12 device removed (HRESULT 0x%08X).", static_cast<unsigned int>(DeviceReason));
		}
	}

	bRenderFailed = true;
	PostQuitMessage(1);
	return false;
}

bool CDirectXRenderingEngine::WaitForGPUCommands()
{
	if (!CheckRenderResult(CommandQueue->Signal(Fence.Get(), ++CurrentFenceIndex), "CommandQueue::Signal"))
	{
		return false;
	}

	const UINT64 CompletedValue = Fence->GetCompletedValue();
	// guoyu:设备移除时 Fence 返回保留值 UINT64_MAX，此时按设备错误处理。
	if (CompletedValue == UINT64_MAX)
	{
		return CheckRenderResult(DXGI_ERROR_DEVICE_REMOVED, "Fence::GetCompletedValue");
	}
	if (CompletedValue >= CurrentFenceIndex)
	{
		return true;
	}

	const HANDLE FenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
	if (!FenceEvent)
	{
		const DWORD Error = GetLastError();
		return CheckRenderResult(HRESULT_FROM_WIN32(Error), "CreateEventW (GPU fence)");
	}

	if (!CheckRenderResult(Fence->SetEventOnCompletion(CurrentFenceIndex, FenceEvent), "Fence::SetEventOnCompletion"))
	{
		CloseHandle(FenceEvent);
		return false;
	}

	const DWORD WaitResult = WaitForSingleObject(FenceEvent, INFINITE);
	const DWORD WaitError = WaitResult == WAIT_FAILED ? GetLastError() : ERROR_GEN_FAILURE;
	CloseHandle(FenceEvent);
	if (WaitResult != WAIT_OBJECT_0)
	{
		return CheckRenderResult(HRESULT_FROM_WIN32(WaitError), "WaitForSingleObject (GPU fence)");
	}

	if (Fence->GetCompletedValue() == UINT64_MAX)
	{
		return CheckRenderResult(DXGI_ERROR_DEVICE_REMOVED, "Fence::GetCompletedValue");
	}
	return true;
}

bool CDirectXRenderingEngine::InitializeDirect3D()
{
	// guoyu:调试层可用时先启用，使其能检查之后创建的 D3D12 设备。
	ComPtr<ID3D12Debug> D3D12Debug;
	if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&D3D12Debug))))
	{
		D3D12Debug->EnableDebugLayer();
	}

	if (!CheckRenderResult(CreateDXGIFactory1(IID_PPV_ARGS(&DXGIFactory)), "CreateDXGIFactory1"))
	{
		return false;
	}

	HRESULT D3dDeviceResult = D3D12CreateDevice(NULL, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&D3dDevice));
	if (FAILED(D3dDeviceResult))
	{
		// guoyu:硬件设备创建失败时改用 WARP 软件适配器，沿用相同的功能级别。
		ComPtr<IDXGIAdapter> WARPAdapter;
		Engine_Log_Warning("Hardware D3D12 device creation failed (HRESULT 0x%08X). Trying WARP.",
			static_cast<unsigned int>(D3dDeviceResult));
		if (!CheckRenderResult(DXGIFactory->EnumWarpAdapter(IID_PPV_ARGS(&WARPAdapter)), "DXGIFactory::EnumWarpAdapter") ||
			!CheckRenderResult(D3D12CreateDevice(WARPAdapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&D3dDevice)),
				"D3D12CreateDevice (WARP)"))
		{
			return false;
		}
	}

	// guoyu:命令队列推进 Fence，CPU 据此等待已经提交的 GPU 工作。
	if (!CheckRenderResult(D3dDevice->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&Fence)), "Device::CreateFence"))
	{
		return false;
	}

	// guoyu:命令列表创建后先关闭，后续上传或绘制时再打开并记录命令。
	D3D12_COMMAND_QUEUE_DESC QueueDesc = {};
	QueueDesc.Type = D3D12_COMMAND_LIST_TYPE::D3D12_COMMAND_LIST_TYPE_DIRECT;//直接
	QueueDesc.Flags = D3D12_COMMAND_QUEUE_FLAGS::D3D12_COMMAND_QUEUE_FLAG_NONE;
	if (!CheckRenderResult(D3dDevice->CreateCommandQueue(&QueueDesc, IID_PPV_ARGS(&CommandQueue)), "Device::CreateCommandQueue") ||
		!CheckRenderResult(D3dDevice->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&CommandAllocator)),
			"Device::CreateCommandAllocator") ||
		!CheckRenderResult(D3dDevice->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, CommandAllocator.Get(), nullptr,
			IID_PPV_ARGS(&GraphicsCommandList)), "Device::CreateCommandList") ||
		!CheckRenderResult(GraphicsCommandList->Close(), "GraphicsCommandList::Close (creation)"))
	{
		return false;
	}

	//多重采样
////////////////////////////////////////////////////////////////////
	D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS QualityLevels;
	QualityLevels.Format = BackBufferFormat;
	QualityLevels.SampleCount = 4;
	QualityLevels.Flags = D3D12_MULTISAMPLE_QUALITY_LEVEL_FLAGS::D3D12_MULTISAMPLE_QUALITY_LEVELS_FLAG_NONE;
	QualityLevels.NumQualityLevels = 0;

	if (!CheckRenderResult(D3dDevice->CheckFeatureSupport(
		D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS, &QualityLevels, sizeof(QualityLevels)),
		"Device::CheckFeatureSupport (multisample quality)"))
	{
		return false;
	}

	M4XQualityLevels = QualityLevels.NumQualityLevels;

	//交换链
////////////////////////////////////////////////////////////////////
	SwapChain.Reset();
	DXGI_SWAP_CHAIN_DESC SwapChainDesc;
	SwapChainDesc.BufferDesc.Width = FEngineRenderConfig::GetRenderConfig()->ClientWidth;
	SwapChainDesc.BufferDesc.Height = FEngineRenderConfig::GetRenderConfig()->ClientHeight;
	SwapChainDesc.BufferDesc.RefreshRate.Numerator = FEngineRenderConfig::GetRenderConfig()->RefreshRate;
	SwapChainDesc.BufferDesc.RefreshRate.Denominator = 1;
	SwapChainDesc.BufferDesc.ScanlineOrdering = DXGI_MODE_SCANLINE_ORDER::DXGI_MODE_SCANLINE_ORDER_UNSPECIFIED;
	SwapChainDesc.BufferDesc.Scaling = DXGI_MODE_SCALING_UNSPECIFIED;
	SwapChainDesc.BufferCount = FEngineRenderConfig::GetRenderConfig()->SwapChainCount;
	SwapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;//使用表面或资源作为输出渲染目标。
	SwapChainDesc.OutputWindow = MainWindowHandle;//指定windows句柄
	SwapChainDesc.Windowed = true;//以窗口运行
	SwapChainDesc.SwapEffect = DXGI_SWAP_EFFECT::DXGI_SWAP_EFFECT_FLIP_DISCARD;
	SwapChainDesc.Flags = DXGI_SWAP_CHAIN_FLAG::DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;//IDXGISwapChain::ResizeTarget
	SwapChainDesc.BufferDesc.Format = BackBufferFormat;//纹理格式

	//多重采样设置
	SwapChainDesc.SampleDesc.Count = GetDXGISampleCount();
	SwapChainDesc.SampleDesc.Quality = GetDXGISampleQuality();

	ComPtr<IDXGISwapChain> CreatedSwapChain;
	if (!CheckRenderResult(DXGIFactory->CreateSwapChain(CommandQueue.Get(), &SwapChainDesc, &CreatedSwapChain),
		"DXGIFactory::CreateSwapChain") ||
		!CheckRenderResult(CreatedSwapChain.As(&SwapChain), "QueryInterface (IDXGISwapChain3)"))
	{
		return false;
	}

	// guoyu:主交换链、动态立方体贴图和屏幕空间效果共用 RTV 描述符堆。
	D3D12_DESCRIPTOR_HEAP_DESC RTVDescriptorHeapDesc;
	RTVDescriptorHeapDesc.NumDescriptors = 
		FEngineRenderConfig::GetRenderConfig()->SwapChainCount + //交换链
		6 + //反射的CubeMap RTV
		6 + //ShadowCubeMap RTV Point Light
		1 + //屏幕法线
		1 + //SSAO
		1;  //双边模糊

	RTVDescriptorHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
	RTVDescriptorHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
	RTVDescriptorHeapDesc.NodeMask = 0;
	if (!CheckRenderResult(D3dDevice->CreateDescriptorHeap(&RTVDescriptorHeapDesc, IID_PPV_ARGS(&RTVHeap)),
		"Device::CreateDescriptorHeap (RTV)"))
	{
		return false;
	}

	//DSV
	D3D12_DESCRIPTOR_HEAP_DESC DSVDescriptorHeapDesc;
	DSVDescriptorHeapDesc.NumDescriptors = 
		1 + //本身深度 Main视口
		1 + //CubeMap深度 反射
		1 + //Shadow 平行光 聚光灯
		1;  //CubeMapShadow 点光源

	DSVDescriptorHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
	DSVDescriptorHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
	DSVDescriptorHeapDesc.NodeMask = 0;
	return CheckRenderResult(D3dDevice->CreateDescriptorHeap(&DSVDescriptorHeapDesc, IID_PPV_ARGS(&DSVHeap)),
		"Device::CreateDescriptorHeap (DSV)");
}

#endif
