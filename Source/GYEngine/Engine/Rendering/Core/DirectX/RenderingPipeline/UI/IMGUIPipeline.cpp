#include "IMGUIPipeline.h"

#if EDITOR_ENGINE
#include "../../../../../../EditorEngine/EditorEngine.h"
#include "../../../../../../EditorEngine/BrowseEditor/Preview/AssetPreviewEditor.h"
#include "../../../../../../EditorEngine/MaterialEditor/MaterialEditor.h"
#endif // EDITOR_ENGINE

FIMGUIPipeline::FIMGUIPipeline()
{

}

HRESULT FIMGUIPipeline::Initialize()
{
	D3D12_DESCRIPTOR_HEAP_DESC HeapDesc{};
	HeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
	HeapDesc.NumDescriptors = 1 + PreviewDescriptorCount;
	HeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
	const HRESULT Result = GetD3D12Device()->CreateDescriptorHeap(&HeapDesc, IID_PPV_ARGS(&DescriptorHeap));
	if (FAILED(Result))
	{
		return Result;
	}

	//版本检测
	IMGUI_CHECKVERSION();

	//主要加载ImGUI配置（Ini）相关的操作
	ImGui::CreateContext();

	// guoyu:用户布局保存在 Saved。首次启动时按实际视口生成默认停靠布局。
	static const std::string EditorIniPath = FEnginePathHelper::GetEngineRootPath() + "\\Saved\\imgui.ini";
	ImGui::GetIO().IniFilename = EditorIniPath.c_str();

	//元件的颜色初始化
	ImGui::StyleColorsDark();
	UnscaledStyle = ImGui::GetStyle();

	//win32初始化 加载对应的DLL和初始化时间等
	if (!ImGui_ImplWin32_Init(GetMainWindowHandle()))
	{
		ImGui::DestroyContext();
		DescriptorHeap.Reset();
		return E_FAIL;
	}
	UpdateDisplayScale();

	const auto CPUDescriptor = DescriptorHeap->GetCPUDescriptorHandleForHeapStart();
	const auto GPUDescriptor = DescriptorHeap->GetGPUDescriptorHandleForHeapStart();
	if (!ImGui_ImplDX12_Init(
		GetD3D12Device().Get(),1,
		DXGI_FORMAT_R8G8B8A8_UNORM, DescriptorHeap.Get(), CPUDescriptor, GPUDescriptor))
	{
		ImGui_ImplWin32_Shutdown();
		ImGui::DestroyContext();
		DescriptorHeap.Reset();
		return E_FAIL;
	}

#if EDITOR_ENGINE
	const UINT CBVDescriptorSize = GetDescriptorHandleIncrementSizeByCBV_SRV_UAV();
	constexpr UINT PreviewIndex = 1;
	AssetPreviewEditor::Configure(
		CD3DX12_CPU_DESCRIPTOR_HANDLE(CPUDescriptor, PreviewIndex, CBVDescriptorSize),
		CD3DX12_GPU_DESCRIPTOR_HANDLE(GPUDescriptor, PreviewIndex, CBVDescriptorSize));
	MaterialEditor::Configure(DescriptorHeap.Get(), PreviewIndex + 1, CBVDescriptorSize);
	GetEditorEngine()->InitializeEditor();
#endif
	return S_OK;
}

void FIMGUIPipeline::Draw(float DeltaTime, D3D12_CPU_DESCRIPTOR_HANDLE EditorTarget)
{
	ID3D12DescriptorHeap* Heap = DescriptorHeap.Get();
	GetGraphicsCommandList()->SetDescriptorHeaps(1, &Heap);
	UpdateDisplayScale();

	//构建PSO(根签名 shader 输入布局) 构建字体
	ImGui_ImplDX12_NewFrame();

	//初始化 视口 手柄 鼠标移动 帧时间
	ImGui_ImplWin32_NewFrame();

	ImGui::NewFrame();

	//绘制
	Tick(DeltaTime);

	ImGui::Render();
	// Asset previews can render to their own target during Tick.
	GetGraphicsCommandList()->OMSetRenderTargets(1, &EditorTarget, FALSE, nullptr);

	ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), GetGraphicsCommandList().Get());
}

void FIMGUIPipeline::Shutdown()
{
	if (!DescriptorHeap)
	{
		return;
	}
#if EDITOR_ENGINE
	GetEditorEngine()->ShutdownEditor();
#endif

	ImGui_ImplDX12_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();
	DescriptorHeap.Reset();
}

void FIMGUIPipeline::UpdateDisplayScale()
{
	const UINT WindowDpi = GetDpiForWindow(GetMainWindowHandle());
	const UINT EffectiveDpi = WindowDpi ? WindowDpi : USER_DEFAULT_SCREEN_DPI;
	if (AppliedDpi == EffectiveDpi)
	{
		return;
	}

	// guoyu:从原始样式重新缩放，避免反复切换 DPI 时累积尺寸误差。
	const float DisplayScale = static_cast<float>(EffectiveDpi) / USER_DEFAULT_SCREEN_DPI;
	ImGui::GetStyle() = UnscaledStyle;
	ImGui::GetStyle().ScaleAllSizes(DisplayScale);
	ImGui::GetIO().FontGlobalScale = DisplayScale;
	AppliedDpi = EffectiveDpi;
	Engine_Log("Editor UI DPI: %u (scale %.2f).", AppliedDpi, DisplayScale);
}

void FIMGUIPipeline::Tick(float DeltaTime)
{
#if EDITOR_ENGINE
	GetEditorEngine()->DrawEditor(DeltaTime);
#endif
}
