#include "DirectXRenderingEngine.h"
#include "CoreObject/CoreMinimalObject.h"

#include <cstdint>
#include "../../../../Config/EngineRenderConfig.h"
#include "../../../../Rendering/Core/Rendering.h"
#include "../../../../Mesh/BoxMesh.h"
#include "../../../../Mesh/SphereMesh.h"
#include "../../../../Mesh/CylinderMesh.h"
#include "../../../../Mesh/PlaneMesh.h"
#include "../../../../Mesh/CustomMesh.h"
#include "../../../../Mesh/PyramidMesh.h"
#include "../../../../Mesh/TorusMesh.h"
#include "../../../../Mesh/Core/MeshManage.h"
#include "../../../../Mesh/Core/Material/Material.h"
#include "../../../../Core/World.h"
#include "../../../../Component/Mesh/Core/MeshComponent.h"
#include "../../../../Manage/LightManage.h"
#include "../../../../Actor/Light/ParallelLight.h"
#include "../../../../Actor/Sky/Fog.h"
#include "../../../../Actor/Sky/Sky.h"
#include "../../../../Core/Camera.h"
#include "../../../../Core/Construction/MacroConstruction.h"
#include "CoreMacro.h"

#if defined(_WIN32)
#include "../../../../Core/WinMainCommandParameters.h"

#if EDITOR_ENGINE
#include "../../../../../EditorEngine/SelectEditor/OperationHandle/MoveArrow.h"
#include "../../../../../EditorEngine/SelectEditor/OperationHandle/RotatorArrow.h"
#include "../../../../../EditorEngine/SelectEditor/OperationHandle/ScalingArrow.h"

extern GMoveArrow* MoveArrow;
extern GScalingArrow* ScalingArrow;
extern GRotatorArrow* RotatorArrow;
#endif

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
	if (!InitializeDirect3D() || !ResizeBackBuffers(RenderConfig->ClientWidth, RenderConfig->ClientHeight))
	{
		return 1;
	}

	MeshManage->Initialize();

	Engine_Log("DirectXRenderingEngine initialization complete.");

	return 0;
}

int CDirectXRenderingEngine::PostInitialize()
{
	Engine_Log("Engine post initialization complete.");

	if (!CheckRenderResult(GraphicsCommandList->Reset(CommandAllocator.Get(), nullptr), "GraphicsCommandList::Reset (initialization)"))
	{
		return 1;
	}

	{
#if EDITOR_ENGINE
		if (GMoveArrow* InMoveArrow = World->CreateActorObject<GMoveArrow>())
		{
			InMoveArrow->CreateMesh();

			MoveArrow = InMoveArrow;
		}

		if (GScalingArrow* InScalingArrow = World->CreateActorObject<GScalingArrow>())
		{
			InScalingArrow->CreateMesh();

			ScalingArrow = InScalingArrow;
		}

		if (GRotatorArrow* InRotatorArrow = World->CreateActorObject<GRotatorArrow>())
		{
			InRotatorArrow->CreateMesh();

			RotatorArrow = InRotatorArrow;
		}
#endif

		//灯光生成
		if (GParallelLight* ParallelLight = World->CreateActorObject<GParallelLight>())
		{
			ParallelLight->SetPosition(XMFLOAT3(10.f, -10.f, 10.f));
			ParallelLight->SetRotation(fvector_3d(30.f, 0.f, 0.f));
			ParallelLight->SetScale(fvector_3d(1));
			ParallelLight->SetLightIntensity(fvector_3d(1.1f,1.1f,1.1f));
		}

		auto FirstMaterial = [](GMesh& Mesh) -> CMaterial*
		{
			const auto* Materials = Mesh.GetMaterials();
			return Materials && !Materials->empty() ? Materials->front() : nullptr;
		};

		constexpr float FloorHeight = -7.3f;
		if (GPlaneMesh* Ground = World->CreateActorObject<GPlaneMesh>())
		{
			Ground->Rename("Gallery Floor");
			Ground->CreateMesh(4.f, 3.f, 20, 20);
			Ground->SetPosition(XMFLOAT3(0.f, FloorHeight, 0.f));
			Ground->SetScale(fvector_3d(50.f, 1.f, 50.f));
			Ground->SetPickup(false);
			if (CMaterial* Material = FirstMaterial(*Ground))
			{
				Material->SetMaterialType(EMaterialType::Lambert);
				Material->SetBaseColor(fvector_4d(0.50f, 0.46f, 0.41f, 1.f));
			}
		}

		// guoyu:主景与配景分布在不同深度，给近景留出空间并保留材质展示。
		if (GTorusMesh* BrickRing = World->CreateActorObject<GTorusMesh>())
		{
			BrickRing->Rename("Brick Ring");
			BrickRing->CreateMesh(5.35f, 1.05f, 48, 24);
			BrickRing->SetPosition(XMFLOAT3(13.9f, -1.4f, 20.5f));
			BrickRing->GActorObject::SetRotation(frotator(65.f, -16.f, -10.f));
			if (CMaterial* Material = FirstMaterial(*BrickRing))
			{
				Material->SetMaterialType(EMaterialType::HalfLambert);
				Material->SetBaseColor("Zhuan");
				Material->SetNormal("Zhuan_NRM");
			}
		}

		if (GCustomMesh* Relief = World->CreateActorObject<GCustomMesh>())
		{
			Relief->Rename("Carved Relief");
			Relief->CreateMesh(FEnginePathHelper::GetEngineContentPath() + "/ShowcaseMesh.fbx");
			Relief->SetPosition(XMFLOAT3(-16.5f, -10.93f, 2.f));
			Relief->SetScale(fvector_3d(0.65f));
			Relief->GActorObject::SetRotation(frotator(0.f, 18.f, 0.f));
			if (CMaterial* Material = FirstMaterial(*Relief))
			{
				Material->SetMaterialType(EMaterialType::HalfLambert);
				Material->SetBaseColor(fvector_4d(0.66f, 0.60f, 0.49f, 1.f));
			}
		}

		if (GSphereMesh* Glass = World->CreateActorObject<GSphereMesh>())
		{
			Glass->Rename("Glass Orb");
			Glass->SetMeshRenderLayerType(EMeshRenderLayerType::RENDERLAYER_OPAQUE_REFLECTOR);
			Glass->CreateMesh(1.45f, 64, 48);
			Glass->SetPosition(XMFLOAT3(5.8f, FloorHeight + 1.45f, -1.6f));
			if (CMaterial* Material = FirstMaterial(*Glass))
			{
				Material->SetMaterialType(EMaterialType::Transparency);
				Material->SetBaseColor(fvector_4d(0.f));
				Material->SetTransparency(1.f);
				Material->SetDynamicReflection(true);
				Material->SetRoughness(0.01f);
				Material->SetFresnelF0(fvector_3d(0.5f));
				Material->SetSpecular(fvector_3d(1.f));
				Material->SetRefractiveValue(1.11f);
			}
		}

		if (GSphereMesh* Brass = World->CreateActorObject<GSphereMesh>())
		{
			Brass->Rename("Brass Orb");
			Brass->CreateMesh(1.75f, 40, 32);
			Brass->SetPosition(XMFLOAT3(-18.5f, FloorHeight + 1.75f, 21.7f));
			if (CMaterial* Material = FirstMaterial(*Brass))
			{
				Material->SetMaterialType(EMaterialType::PBR);
				Material->SetBaseColor(fvector_4d(0.79f, 0.57f, 0.31f, 1.f));
				Material->SetRoughness(0.28f);
				Material->SetMetallicity(0.82f);
			}
		}

		if (GCylinderMesh* Column = World->CreateActorObject<GCylinderMesh>())
		{
			Column->Rename("Short Column");
			Column->CreateMesh(1.1f, 1.35f, 1.9f, 32, 4);
			Column->SetPosition(XMFLOAT3(1.7f, FloorHeight + 0.95f, 20.f));
			if (CMaterial* Material = FirstMaterial(*Column))
			{
				Material->SetMaterialType(EMaterialType::HalfLambert);
				Material->SetBaseColor(fvector_4d(0.45f, 0.47f, 0.52f, 1.f));
			}
		}

		constexpr float PedestalHeight = 1.3f;
		if (GBoxMesh* Pedestal = World->CreateActorObject<GBoxMesh>())
		{
			Pedestal->Rename("Stone Plinth");
			Pedestal->CreateMesh(PedestalHeight, 4.8f, 3.6f);
			Pedestal->SetPosition(XMFLOAT3(21.f, FloorHeight + PedestalHeight * 0.5f, 12.5f));
			Pedestal->GActorObject::SetRotation(frotator(0.f, -18.f, 0.f));
			if (CMaterial* Material = FirstMaterial(*Pedestal))
			{
				Material->SetMaterialType(EMaterialType::HalfLambert);
				Material->SetBaseColor(fvector_4d(0.32f, 0.34f, 0.39f, 1.f));
			}
		}

		if (GSphereMesh* Ceramic = World->CreateActorObject<GSphereMesh>())
		{
			Ceramic->Rename("Ceramic Orb");
			Ceramic->CreateMesh(1.f, 36, 28);
			Ceramic->SetPosition(XMFLOAT3(21.6f, FloorHeight + PedestalHeight + 1.f, 12.2f));
			if (CMaterial* Material = FirstMaterial(*Ceramic))
			{
				Material->SetMaterialType(EMaterialType::PBR);
				Material->SetBaseColor(fvector_4d(0.26f, 0.63f, 0.64f, 1.f));
				Material->SetRoughness(0.42f);
				Material->SetMetallicity(0.05f);
			}
		}

		if (GPyramidMesh* Wedge = World->CreateActorObject<GPyramidMesh>())
		{
			Wedge->Rename("Ochre Wedge");
			Wedge->CreateMesh(EPyramidNumberSides::Pyramid_3, 1, 1);
			Wedge->SetPosition(XMFLOAT3(-8.2f, FloorHeight + 1.f, -1.f));
			Wedge->GActorObject::SetRotation(frotator(0.f, 36.f, 0.f));
			if (CMaterial* Material = FirstMaterial(*Wedge))
			{
				Material->SetMaterialType(EMaterialType::HalfLambert);
				Material->SetBaseColor(fvector_4d(0.78f, 0.43f, 0.18f, 1.f));
			}
		}

		if (GSky* InSky = World->CreateActorObject<GSky>())//天空
		{
			InSky->SetPosition(XMFLOAT3(0.f, 0.f, 0.f));
		}

		//雾的实例
		if (GFog* Fog = World->CreateActorObject<GFog>())
		{
			Fog->SetFogColor(fvector_color(0.7f, 0.7f, 0.9f,1.f));
			Fog->SetFogStart(10.f);
			Fog->SetFogRange(500.f);
		
			Fog->SetFogHeight(5000.f);
			Fog->SetFogTransparentCoefficient(0.00f);
		
		}

	}
	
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

	Engine_Log("Default scene ready: %u actors (including environment and editor helpers).",
		static_cast<unsigned int>(World->GetActors().size()));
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

	EndSetMainViewportRenderTarget();

	if (!CheckRenderResult(GraphicsCommandList->Close(), "GraphicsCommandList::Close (frame)"))
	{
		return;
	}

	ID3D12CommandList* CommandList[] = { GraphicsCommandList.Get() };
	CommandQueue->ExecuteCommandLists(_countof(CommandList), CommandList);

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
	//指向哪个资源 转换其状态
	CD3DX12_RESOURCE_BARRIER ResourceBarrierPresent = CD3DX12_RESOURCE_BARRIER::Transition(GetCurrentSwapBuff(),
		D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);

	GraphicsCommandList->ResourceBarrier(1, &ResourceBarrierPresent);

	//需要每帧执行
	//绑定矩形框
	GraphicsCommandList->RSSetViewports(1, &World->GetCamera()->ViewportInfo);
	GraphicsCommandList->RSSetScissorRects(1, &World->GetCamera()->ViewportScissorRect);

	//输出的合并阶段
	D3D12_CPU_DESCRIPTOR_HANDLE SwapBufferView = GetCurrentSwapBufferView();
	D3D12_CPU_DESCRIPTOR_HANDLE DepthStencilView = GetCurrentDepthStencilView();
	GraphicsCommandList->OMSetRenderTargets(1, &SwapBufferView,
		true, &DepthStencilView);
}

void CDirectXRenderingEngine::EndSetMainViewportRenderTarget()
{
	CD3DX12_RESOURCE_BARRIER ResourceBarrierPresentRenderTarget = CD3DX12_RESOURCE_BARRIER::Transition(GetCurrentSwapBuff(),
		D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
	GraphicsCommandList->ResourceBarrier(1, &ResourceBarrierPresentRenderTarget);
}

void CDirectXRenderingEngine::ClearMainSwapChainCanvas()
{
	CD3DX12_RESOURCE_BARRIER SwapBufferRenderTargetBarrier = CD3DX12_RESOURCE_BARRIER::Transition(
		GetCurrentSwapBuff(),
		D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
	GraphicsCommandList->ResourceBarrier(1, &SwapBufferRenderTargetBarrier);

	//清除画布
	GraphicsCommandList->ClearRenderTargetView(GetCurrentSwapBufferView(),
		DirectX::Colors::Black,
		0, nullptr);

	CD3DX12_RESOURCE_BARRIER SwapBufferPresentBarrier = CD3DX12_RESOURCE_BARRIER::Transition(
		GetCurrentSwapBuff(),
		D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
	GraphicsCommandList->ResourceBarrier(1, &SwapBufferPresentBarrier);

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
	//Debug
	ComPtr<ID3D12Debug> D3D12Debug;
	if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&D3D12Debug))))
	{
		D3D12Debug->EnableDebugLayer();
	}

	////////////////////////////////////////////////////////////////////////////////////////
		//HRESULT
		//S_OK				0x00000000
		//E_UNEXPECTED		0x8000FFFF 意外的失败
		//E_NOTIMPL			0x80004001 未实现
		//E_OUTOFMEMORY		0x8007000E 未能分配所需的内存
		//E_INVALIDARG		0x80070057 一个或多个参数无效 
		//E_NOINTERFACE		0x80004002 不支持此接口
		//E_POINTER			0x80004003 无效指针
		//E_HANDLE			0x80070006 无效句柄
		//E_ABORT			0x80004004 操作终止
		//E_FAIL			0x80004005 错误
		//E_ACCESSDENIED	0x80070005 一般的访问被拒绝错误
	if (!CheckRenderResult(CreateDXGIFactory1(IID_PPV_ARGS(&DXGIFactory)), "CreateDXGIFactory1"))
	{
		return false;
	}

	/*
	D3D_FEATURE_LEVEL_9_1  目标功能级别支持Direct3D 9.1包含 shader model 2.
	D3D_FEATURE_LEVEL_9_2  目标功能级别支持Direct3D 9.2包含 shader model 2.
	D3D_FEATURE_LEVEL_9_3  目标功能级别支持Direct3D 9.3包含 shader model 3.
	D3D_FEATURE_LEVEL_10_0 目标功能级别支持Direct3D 10.0包含 shader model 4.
	D3D_FEATURE_LEVEL_10_1 目标功能级别支持Direct3D 10.1包含 shader model 4.
	D3D_FEATURE_LEVEL_11_0 目标功能级别支持Direct3D 11.0包含 shader model 5.
	*/

	HRESULT D3dDeviceResult = D3D12CreateDevice(NULL, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&D3dDevice));
	if (FAILED(D3dDeviceResult))
	{
		//warp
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

	//创建Fence对象 为了CPU和GPU同步作准备
	//D3D12_FENCE_FLAG_NONE 
	//D3D11_FENCE_FLAG_SHARED
	//D3D11_FENCE_FLAG_SHARED_CROSS_ADAPTER
	/*
	Fence->SetEventOnCompletion
	执行命令
	提交呈现
	Queue->Signal
	wait
	*/
	if (!CheckRenderResult(D3dDevice->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&Fence)), "Device::CreateFence"))
	{
		return false;
	}

	//初始化命令对象
////////////////////////////////////////////////////////////////////////////////////////
	//INT Priority 
	//D3D12_COMMAND_QUEUE_PRIORITY
	//D3D12_COMMAND_QUEUE_PRIORITY_NORMAL
	//D3D12_COMMAND_QUEUE_PRIORITY_HIGH
	//NodeMask 指示该命令队列应在哪个GPU节点上执行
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
	//DXGI_USAGE_BACK_BUFFER //
	//DXGI_USAGE_READ_ONLY 
	//DXGI_USAGE_SHADER_INPUT
	//DXGI_USAGE_SHARED
	//DXGI_USAGE_UNORDERED_ACCESS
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

	//资源描述符
	////////////////////////////////////////////////////////////////////
	//D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV	//CBV常量缓冲区视图 SRV着色器资源视图 UAV无序访问视图
	//D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER		//采样器视图
	//D3D12_DESCRIPTOR_HEAP_TYPE_RTV			//渲染目标的视图资源
	//D3D12_DESCRIPTOR_HEAP_TYPE_DSV			//深度/模板的视图资源
	//RTV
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
