#include "DirectXRenderingEngine.h"
#include "CoreObject/CoreMinimalObject.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include "../../../../Config/EngineRenderConfig.h"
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
		!ResizeBackBuffers(RenderConfig->ClientWidth, RenderConfig->ClientHeight))
	{
		return 1;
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

void CDirectXRenderingEngine::UpdateCalculations(float DeltaTime, const FViewportInfo& ViewportInfo)
{
	if (!bRenderFailed)
	{
		MeshManage->UpdateCalculations(DeltaTime, ViewportInfo);
	}
}

void CDirectXRenderingEngine::Tick(float DeltaTime)
{
	if (bRenderFailed || !CheckRenderResult(CommandAllocator->Reset(), "CommandAllocator::Reset (frame)"))
	{
		return;
	}

	MeshManage->PreDraw(DeltaTime);

	StartSetMainViewportRenderTarget();

	MeshManage->Draw(DeltaTime);
	MeshManage->PostDraw(DeltaTime);

	ComposeSceneColor();
	MeshManage->GetRenderingPipeline()->DrawEditor(DeltaTime, GetCurrentSwapBufferView());
	EndSetMainViewportRenderTarget();

	if (!CheckRenderResult(GraphicsCommandList->Close(), "GraphicsCommandList::Close (frame)"))
	{
		return;
	}

	ID3D12CommandList* CommandList[] = { GraphicsCommandList.Get() };
	CommandQueue->ExecuteCommandLists(_countof(CommandList), CommandList);

	// guoyu:当前复用同一个命令分配器，本帧提交后等待 GPU 完成，再进入下一帧。
	if (CheckRenderResult(SwapChain->Present(0, 0), "SwapChain::Present"))
	{
		WaitForGPUCommands();
	}
}

void CDirectXRenderingEngine::OnResize(int InWidth, int InHeight)
{
	if (bRenderFailed || InWidth < 2 || InHeight < 2)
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

bool CDirectXRenderingEngine::ResizeBackBuffers(int Width, int Height)
{
	// guoyu:等待 GPU 用完旧缓冲区，再释放旧资源并重建交换链后缓冲区和深度缓冲区。
	if (!WaitForGPUCommands())
	{
		return false;
	}

	for (auto& Buffer : SwapChainBuffer)
	{
		Buffer.Reset();
	}
	DepthStencilBuffer.Reset();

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
	SRVDesc.NumDescriptors = 1;
	SRVDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
	if (!CheckRenderResult(D3dDevice->CreateDescriptorHeap(&RTVDesc, IID_PPV_ARGS(&SceneColorRTVHeap)),
		"Device::CreateDescriptorHeap (scene color RTV)") ||
		!CheckRenderResult(D3dDevice->CreateDescriptorHeap(&SRVDesc, IID_PPV_ARGS(&SceneColorSRVHeap)),
			"Device::CreateDescriptorHeap (tone map SRV)"))
	{
		return false;
	}

	CD3DX12_DESCRIPTOR_RANGE SceneColorRange;
	SceneColorRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);
	CD3DX12_ROOT_PARAMETER Parameters[2];
	Parameters[0].InitAsDescriptorTable(1, &SceneColorRange, D3D12_SHADER_VISIBILITY_PIXEL);
	Parameters[1].InitAsConstants(1, 0, 0, D3D12_SHADER_VISIBILITY_PIXEL);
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
	FShader PixelShader;
	if (!CheckRenderResult(VertexShader.CompileShaders(ShaderPath, "VertexShaderMain", "vs_5_1"),
		"Compile tone map vertex shader") ||
		!CheckRenderResult(PixelShader.CompileShaders(ShaderPath, "PixelShaderAntiAlias", "ps_5_1"),
			"Compile tone map pixel shader"))
	{
		return false;
	}

	D3D12_GRAPHICS_PIPELINE_STATE_DESC Desc = {};
	Desc.pRootSignature = ToneMapRootSignature.Get();
	Desc.VS = { VertexShader.GetBufferPointer(), VertexShader.GetBufferSize() };
	Desc.PS = { PixelShader.GetBufferPointer(), PixelShader.GetBufferSize() };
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
	return CheckRenderResult(D3dDevice->CreateGraphicsPipelineState(&Desc, IID_PPV_ARGS(&ToneMapPipeline)),
		"Device::CreateGraphicsPipelineState (tone map)");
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
	D3dDevice->CreateShaderResourceView(SceneColorBuffer.Get(), &SRVDesc, SceneColorSRVHeap->GetCPUDescriptorHandleForHeapStart());
	return true;
}

int CDirectXRenderingEngine::PreShutdown()
{


	Engine_Log("Engine post exit complete.");
	return 0;
}

int CDirectXRenderingEngine::Shutdown()
{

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

void CDirectXRenderingEngine::ComposeSceneColor(float InExposureEV)
{
	// guoyu:场景以线性浮点格式完成混合，呈现前才做曝光和色调映射。
	const D3D12_RESOURCE_BARRIER Barriers[] = {
		CD3DX12_RESOURCE_BARRIER::Transition(SceneColorBuffer.Get(),
			D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE),
		CD3DX12_RESOURCE_BARRIER::Transition(GetCurrentSwapBuff(),
			D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET)
	};
	GraphicsCommandList->ResourceBarrier(2, Barriers);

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
	GraphicsCommandList->SetPipelineState(ToneMapPipeline.Get());
	GraphicsCommandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	GraphicsCommandList->DrawInstanced(3, 1, 0, 0);

	const auto RestoreSceneColor = CD3DX12_RESOURCE_BARRIER::Transition(SceneColorBuffer.Get(),
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
	GraphicsCommandList->ResourceBarrier(1, &RestoreSceneColor);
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
