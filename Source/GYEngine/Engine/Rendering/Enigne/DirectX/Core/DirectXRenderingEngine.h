#pragma once
#include "../../Core/RenderingEngine.h"
#include "../../../../Core/Viewport/ViewportInfo.h"

#include <chrono>
#include <filesystem>

class CLightManage;
class CMeshManage;
class CWorld;
class CDirectXRenderingEngine :public CRenderingEngine
{
	friend class IDirectXDeviceInterfece;
	friend class CWindowsEngine;
public:
	struct FFramePerformance
	{
		double FramesPerSecond = 0.0;
		double CpuRenderMilliseconds = 0.0;
		double GpuSceneMilliseconds = 0.0;
	};

	CDirectXRenderingEngine();
	~CDirectXRenderingEngine();

	virtual int PreInitialize(FWinMainCommandParameters InParameters);

	virtual int Initialize(FWinMainCommandParameters InParameters);
	virtual int PostInitialize();

	virtual void UpdateCalculations(float DeltaTime,const FViewportInfo &ViewportInfo);
	virtual void Tick(float DeltaTime);
	virtual void OnResize(int InWidth, int InHeight);

	virtual int PreShutdown();
	virtual int Shutdown();
	virtual int PostShutdown();

	void EnableLightingBaseline(const std::filesystem::path& OutputDirectory);
	int GetLightingBaselineResult() const;
	const FFramePerformance& GetFramePerformance() const { return FramePerformance; }
public:
	void StartSetMainViewportRenderTarget();
	void ComposeSceneColor(float InExposureEV = 0.f);
	void EndSetMainViewportRenderTarget();
	void ClearMainSwapChainCanvas();

public:
	ID3D12Resource* GetCurrentSwapBuff() const;
	ID3D12Resource* GetSceneColorBuffer() const { return SceneColorBuffer.Get(); }
	D3D12_CPU_DESCRIPTOR_HANDLE GetCurrentSwapBufferView() const;
	D3D12_CPU_DESCRIPTOR_HANDLE GetCurrentDepthStencilView() const;

public:
	DXGI_FORMAT GetBackBufferFormat() const { return BackBufferFormat; }
	static constexpr DXGI_FORMAT SceneColorFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;
	DXGI_FORMAT GetDepthStencilFormat() const { return DepthStencilFormat; }
	UINT GetDXGISampleCount()const;
	UINT GetDXGISampleQuality()const;

	CMeshManage* GetMeshManage() const{ return MeshManage; }
	CLightManage* GetLightManage() const { return LightManage; }
protected:
	bool BeginSceneUpload();
	bool CheckRenderResult(HRESULT Result, const char* Operation);
	bool WaitForGPUCommands();
	bool InitializeDirect3D();
	bool ResizeBackBuffers(int Width, int Height);
	bool BuildToneMapPipeline();
	bool ResizeSceneColor(int Width, int Height);

private:
	void InitializeFrameTiming();
	void UpdateFramePerformance(double CpuRenderMilliseconds);
	bool InitializeLightingBaseline();
	void RecordLightingBaselineReadback();
	bool WriteLightingBaselineResults();

	FFramePerformance FramePerformance;
	std::chrono::steady_clock::time_point FrameRateWindowStart{};
	UINT PresentedFrames = 0;
	ComPtr<ID3D12QueryHeap> FrameTimestampQueries;
	ComPtr<ID3D12Resource> FrameTimestampReadback;
	UINT64 FrameTimestampFrequency = 0;

	std::filesystem::path LightingBaselineOutputDirectory;
	ComPtr<ID3D12QueryHeap> LightingBaselineQueries;
	ComPtr<ID3D12Resource> LightingBaselineTimestamps;
	ComPtr<ID3D12Resource> LightingBaselineImage;
	D3D12_PLACED_SUBRESOURCE_FOOTPRINT LightingBaselineImageFootprint{};
	UINT64 LightingBaselineTimestampFrequency = 0;
	UINT64 LightingBaselineImageBytes = 0;
	UINT LightingBaselineFrame = 0;
	int LightingBaselineResult = -1;

protected:
	CLightManage* LightManage;
	CMeshManage* MeshManage;
	CWorld* World = nullptr;
protected:
	UINT64 CurrentFenceIndex;
	int BackBufferWidth = 0;
	int BackBufferHeight = 0;
	bool bRenderFailed = false;

	ComPtr<IDXGIFactory4> DXGIFactory;//创建 DirectX 图形基础结构 (DXGI) 对象
	ComPtr<ID3D12Device> D3dDevice;//创建命令分配器、命令列表、命令队列、Fence、资源、管道状态对象、堆、根签名、采样器和许多资源视图
	ComPtr<ID3D12Fence> Fence;//一个用于同步 CPU 和一个或多个 GPU 的对象。

	ComPtr<ID3D12CommandQueue> CommandQueue;//队列
	ComPtr<ID3D12CommandAllocator> CommandAllocator; //存储
	ComPtr<ID3D12GraphicsCommandList> GraphicsCommandList;//命令列表

	ComPtr<IDXGISwapChain3> SwapChain;

	//描述符对象和堆
	ComPtr<ID3D12DescriptorHeap> RTVHeap;
	ComPtr<ID3D12DescriptorHeap> DSVHeap;

	vector<ComPtr<ID3D12Resource>> SwapChainBuffer;
	ComPtr<ID3D12Resource> DepthStencilBuffer;
	ComPtr<ID3D12Resource> SceneColorBuffer;
	ComPtr<ID3D12DescriptorHeap> SceneColorRTVHeap;
	ComPtr<ID3D12DescriptorHeap> SceneColorSRVHeap;
	ComPtr<ID3D12RootSignature> ToneMapRootSignature;
	ComPtr<ID3D12PipelineState> ToneMapPipeline;
protected:
	UINT M4XQualityLevels;
	bool bMSAA4XEnabled;
	DXGI_FORMAT BackBufferFormat;
	DXGI_FORMAT DepthStencilFormat;
	UINT RTVDescriptorSize;
};
