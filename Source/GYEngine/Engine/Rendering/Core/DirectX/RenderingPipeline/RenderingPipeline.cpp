#include "RenderingPipeline.h"
#include "../../../../Component/Mesh/Core/MeshComponentType.h"
#include "../../../../Config/EngineRenderConfig.h"
#include "../../../../Platform/Windows/WindowsEngine.h"
#include "../../../Enigne/DirectX/Core/DirectXRenderingEngine.h"
#include "RootSignature/DirectXRootSignatureType.h"

namespace
{
	constexpr std::array<DXGI_FORMAT, DeferredRenderTargetCount> DeferredTargetFormats = {
		DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT,
		DXGI_FORMAT_R32G32B32A32_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT };
}

FRenderingPipeline::FRenderingPipeline()
	: GeometryMap(RenderLayer)
{

}

void FRenderingPipeline::BuildMesh(const size_t InMeshHash, CMeshComponent* InMesh, const FSkinnedMeshRenderingData& MeshData)
{
	GeometryMap.BuildMesh(InMeshHash, InMesh, MeshData);
}

void FRenderingPipeline::BuildMesh(const size_t InMeshHash, CMeshComponent* InMesh, const FMeshRenderingData& MeshData)
{
	GeometryMap.BuildMesh(InMeshHash,InMesh, MeshData);
}

void FRenderingPipeline::DuplicateMesh(CMeshComponent* InMesh, std::shared_ptr<FRenderingData>& MeshData)
{
	GeometryMap.DuplicateMesh(InMesh, MeshData);
}

bool FRenderingPipeline::FindMeshRenderingDataByHash(const size_t& InHash, std::shared_ptr<FRenderingData>& MeshData, int InRenderLayerIndex)
{
	return GeometryMap.FindMeshRenderingDataByHash(InHash, MeshData, InRenderLayerIndex);
}

void FRenderingPipeline::UpdateCalculations(float DeltaTime, const FViewportInfo& ViewportInfo)
{
	SSAO.UpdateCalculations(DeltaTime, ViewportInfo);
	DynamicCubeMap.UpdateCalculations(DeltaTime, ViewportInfo);
	GeometryMap.UpdateCalculations(DeltaTime, ViewportInfo);
	RenderLayer.UpdateCalculations(DeltaTime, ViewportInfo);
}

void FRenderingPipeline::OnResize(int InWidth, int InHeight)
{
	SSAO.OnResize(InWidth,InHeight);
	DynamicCubeMap.OnResize(InWidth, InHeight);
	GeometryMap.OnResize(InWidth, InHeight);
	RenderLayer.OnResize(InWidth, InHeight);
}

void FRenderingPipeline::BuildPipeline()
{																									//初始化GPS描述
	DirectXPipelineState.ResetGraphicsPipelineDesc();

	//渲染层级的初始化
	RenderLayer.Initialize(&GeometryMap,&DirectXPipelineState);

	//统一排序对渲染层级进行排序
	RenderLayer.Sort();

	//读取贴图纹理
	GeometryMap.LoadTexture();

	//构建雾气
	GeometryMap.BuildFog();

	//构建动态的CubeMap
	DynamicCubeMap.Initialize(
		&GeometryMap,
		&DirectXPipelineState,
		&RenderLayer);

	SSAO.Initialize(
		&GeometryMap,
		&DirectXPipelineState,
		&RenderLayer);

	SSAO.Initialize(GetViewportWidth(),GetViewportHeight());
	
	GeometryMap.DynamicShadowMap.Initialize(
		&GeometryMap,
		&DirectXPipelineState,
		&RenderLayer);

	GeometryMap.DynamicShadowCubeMap.Initialize(
		&GeometryMap,
		&DirectXPipelineState,
		&RenderLayer);

	//构建根签名
	RootSignature.BuildRootSignature(GeometryMap.GetDrawTexture2DResourcesNumber());
	DirectXPipelineState.BindRootSignature(RootSignature.GetRootSignature());

	//构建模型
	GeometryMap.Build();

	//构建动态反射Mesh
	GeometryMap.BuildDynamicReflectionMesh();

	//构建常量描述堆
	const bool bDeferred = FEngineRenderConfig::GetRenderConfig()->RenderPipeline == ERenderPipeline::Deferred;
	GeometryMap.BuildDescriptorHeap(bDeferred ? DeferredRenderTargetCount : 0);

	SSAO.BuildDescriptors();

	//初始化CubeMap 摄像机
	DynamicCubeMap.BuildViewport(fvector_3d(0.f, 0.f, 0.f));

	//构建深度模板描述
	DynamicCubeMap.BuildDepthStencilDescriptor();

	//构建RTVDes
	DynamicCubeMap.BuildRenderTargetDescriptor();

	//构建深度模板
	DynamicCubeMap.BuildDepthStencil();

	//构建阴影
	GeometryMap.BuildShadow();

	//构建常量缓冲区
	GeometryMap.BuildMeshConstantBuffer();

	//构建材质常量缓冲区
	GeometryMap.BuildMaterialShaderResourceView();

	//构建灯光常量缓冲区
	GeometryMap.BuildLightConstantBuffer();

	//构建我们的视口常量缓冲区视图
	GeometryMap.BuildViewportConstantBufferView();

	//构建贴图
	GeometryMap.BuildTextureConstantBuffer();

	//构建雾气常量缓冲区
	GeometryMap.BuildFogConstantBuffer();

	//蒙皮
	GeometryMap.BuildSkinnedMeshConstantBuffer();

	//构建SSAO
	SSAO.Build();

	//存储一个默认的GPS描述数据
	DirectXPipelineState.SaveDefaultGraphicsPipelineDesc();

	//通过层级来构建PSO
	RenderLayer.BuildPSO();
	if (bDeferred)
	{
		DeferredBuildResult = BuildDeferredPipeline();
	}
}

HRESULT FRenderingPipeline::BuildDeferredPipeline()
{
	const auto* Renderer = GetEngine()->GetRenderingEngine();
	if (Renderer->GetDXGISampleCount() != 1)
	{
		Engine_Log_Error("The deferred render pipeline requires single-sample scene targets.");
		return E_NOTIMPL;
	}

	const auto StaticLayer = RenderLayer.FindByRenderLayer(RENDERLAYER_OPAQUE);
	const auto SkinnedLayer = RenderLayer.FindByRenderLayer(RENDERLAYER_SKINNED_OPAQUE);
	std::vector<ShaderType::FShaderMacro> Macros;
	StaticLayer->BuildShaderMacro(Macros);
	std::vector<D3D_SHADER_MACRO> ShaderMacros;
	ShaderType::ToD3DShaderMacro(Macros, ShaderMacros);
	const auto ShaderPath = StaticLayer->BuildShadersPaths(L"MeshSurface");
	FShader GeometryPixelShader, LightingVertexShader, LightingPixelShader;
	if (FAILED(GeometryPixelShader.CompileShaders(ShaderPath, "PixelShaderGBuffer", "ps_5_1", ShaderMacros.data())) ||
		FAILED(LightingVertexShader.CompileShaders(ShaderPath, "VertexShaderDeferredLighting", "vs_5_1", ShaderMacros.data())) ||
		FAILED(LightingPixelShader.CompileShaders(ShaderPath, "PixelShaderDeferredLighting", "ps_5_1", ShaderMacros.data())))
	{
		Engine_Log_Error("Could not compile the deferred render pipeline shaders.");
		return E_FAIL;
	}

	DirectXPipelineState.BuildParam();
	auto Geometry = DirectXPipelineState.GetGPSDesc();
	Geometry.NumRenderTargets = DeferredRenderTargetCount;
	std::copy(DeferredTargetFormats.begin(), DeferredTargetFormats.end(), Geometry.RTVFormats);
	Geometry.PS = { GeometryPixelShader.GetBufferPointer(), GeometryPixelShader.GetBufferSize() };
	StaticLayer->BindGeometryShader(Geometry);
	const auto Device = GetD3D12Device();
	HRESULT Result = Device->CreateGraphicsPipelineState(&Geometry, IID_PPV_ARGS(&DeferredStaticGeometry));
	if (FAILED(Result))
	{
		Engine_Log_Error("Could not create the static deferred geometry pipeline state.");
		return Result;
	}
	SkinnedLayer->BindGeometryShader(Geometry);
	Result = Device->CreateGraphicsPipelineState(&Geometry, IID_PPV_ARGS(&DeferredSkinnedGeometry));
	if (FAILED(Result))
	{
		Engine_Log_Error("Could not create the skinned deferred geometry pipeline state.");
		return Result;
	}

	auto Lighting = DirectXPipelineState.GetGPSDesc();
	Lighting.VS = { LightingVertexShader.GetBufferPointer(), LightingVertexShader.GetBufferSize() };
	Lighting.PS = { LightingPixelShader.GetBufferPointer(), LightingPixelShader.GetBufferSize() };
	Lighting.InputLayout = {};
	Lighting.DepthStencilState.DepthEnable = FALSE;
	Lighting.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
	Lighting.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	Result = Device->CreateGraphicsPipelineState(&Lighting, IID_PPV_ARGS(&DeferredLighting));
	if (FAILED(Result))
	{
		Engine_Log_Error("Could not create the deferred lighting pipeline state.");
		return Result;
	}

	const D3D12_DESCRIPTOR_HEAP_DESC Heap = { D3D12_DESCRIPTOR_HEAP_TYPE_RTV, DeferredRenderTargetCount };
	Result = Device->CreateDescriptorHeap(&Heap, IID_PPV_ARGS(&DeferredRTVHeap));
	if (FAILED(Result))
	{
		Engine_Log_Error("Could not allocate deferred render target descriptors.");
	}
	return Result;
}

HRESULT FRenderingPipeline::PrepareDeferredTargets()
{
	const auto Scene = GetEngine()->GetRenderingEngine()->GetSceneColorBuffer()->GetDesc();
	if (DeferredTargets.front())
	{
		const auto Existing = DeferredTargets.front()->GetDesc();
		if (Existing.Width == Scene.Width && Existing.Height == Scene.Height)
		{
			return S_OK;
		}
	}

	// Rendering and resize wait for prior GPU work. Swap after creating every new image.
	const auto Device = GetD3D12Device();
	const CD3DX12_HEAP_PROPERTIES Heap(D3D12_HEAP_TYPE_DEFAULT);
	std::array<ComPtr<ID3D12Resource>, DeferredRenderTargetCount> NewTargets;
	for (UINT Index = 0; Index < DeferredRenderTargetCount; ++Index)
	{
		const auto Format = DeferredTargetFormats[Index];
		const auto Description = CD3DX12_RESOURCE_DESC::Tex2D(Format, Scene.Width, Scene.Height, 1, 1, 1, 0,
			D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
		D3D12_CLEAR_VALUE Clear{};
		Clear.Format = Format;
		const HRESULT Result = Device->CreateCommittedResource(&Heap, D3D12_HEAP_FLAG_NONE, &Description,
			D3D12_RESOURCE_STATE_RENDER_TARGET, &Clear, IID_PPV_ARGS(&NewTargets[Index]));
		if (FAILED(Result))
		{
			Engine_Log_Error("Could not allocate a deferred render target.");
			return Result;
		}
	}

	const UINT RTVStride = GetDescriptorHandleIncrementSizeByRTV();
	const UINT SRVStride = GetDescriptorHandleIncrementSizeByCBV_SRV_UAV();
	CD3DX12_CPU_DESCRIPTOR_HANDLE RTV(DeferredRTVHeap->GetCPUDescriptorHandleForHeapStart());
	CD3DX12_CPU_DESCRIPTOR_HANDLE SRV(GeometryMap.GetHeap()->GetCPUDescriptorHandleForHeapStart(),
		GeometryMap.GetDeferredDescriptorIndex(), SRVStride);
	for (const auto& Target : NewTargets)
	{
		Device->CreateRenderTargetView(Target.Get(), nullptr, RTV);
		Device->CreateShaderResourceView(Target.Get(), nullptr, SRV);
		RTV.Offset(1, RTVStride);
		SRV.Offset(1, SRVStride);
	}
	DeferredTargets = std::move(NewTargets);
	return S_OK;
}

void FRenderingPipeline::DrawDeferredOpaque(float DeltaTime)
{
	// Keep existing shading for material models outside the G-buffer contract.
	RenderLayer.ResetPSO(RENDERLAYER_OPAQUE);
	RenderLayer.DrawMesh(DeltaTime, RENDERLAYER_OPAQUE, RC_ForwardOpaque);
	RenderLayer.ResetPSO(RENDERLAYER_SKINNED_OPAQUE);
	RenderLayer.DrawMesh(DeltaTime, RENDERLAYER_SKINNED_OPAQUE, RC_ForwardOpaque);

	const auto CommandList = GetGraphicsCommandList();
	const auto FirstTarget = DeferredRTVHeap->GetCPUDescriptorHandleForHeapStart();
	const auto Depth = GetEngine()->GetRenderingEngine()->GetCurrentDepthStencilView();
	const UINT RTVStride = GetDescriptorHandleIncrementSizeByRTV();
	const float Clear[4] = {};
	for (UINT Index = 0; Index < DeferredRenderTargetCount; ++Index)
	{
		CommandList->ClearRenderTargetView(CD3DX12_CPU_DESCRIPTOR_HANDLE(FirstTarget, Index, RTVStride), Clear, 0, nullptr);
	}
	CommandList->OMSetRenderTargets(DeferredRenderTargetCount, &FirstTarget, TRUE, &Depth);
	CommandList->SetPipelineState(DeferredStaticGeometry.Get());
	RenderLayer.DrawMesh(DeltaTime, RENDERLAYER_OPAQUE, RC_DeferredOpaque);
	CommandList->SetPipelineState(DeferredSkinnedGeometry.Get());
	RenderLayer.DrawMesh(DeltaTime, RENDERLAYER_SKINNED_OPAQUE, RC_DeferredOpaque);

	StartSetMainViewportRenderTarget();
	std::array<D3D12_RESOURCE_BARRIER, DeferredRenderTargetCount> Barriers;
	for (UINT Index = 0; Index < DeferredRenderTargetCount; ++Index)
	{
		Barriers[Index] = CD3DX12_RESOURCE_BARRIER::Transition(DeferredTargets[Index].Get(),
			D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
	}
	CommandList->ResourceBarrier(DeferredRenderTargetCount, Barriers.data());
	const CD3DX12_GPU_DESCRIPTOR_HANDLE Tables(GeometryMap.GetHeap()->GetGPUDescriptorHandleForHeapStart(),
		GeometryMap.GetDeferredDescriptorIndex(), GetDescriptorHandleIncrementSizeByCBV_SRV_UAV());
	CommandList->SetGraphicsRootDescriptorTable(Signature_DeferredTextures, Tables);
	CommandList->SetPipelineState(DeferredLighting.Get());
	CommandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	CommandList->DrawInstanced(3, 1, 0, 0);
	bDrewDeferredLighting = true;
	for (auto& Barrier : Barriers)
	{
		std::swap(Barrier.Transition.StateBefore, Barrier.Transition.StateAfter);
	}
	CommandList->ResourceBarrier(DeferredRenderTargetCount, Barriers.data());
}

void FRenderingPipeline::PreDraw(float DeltaTime)
{
	PreDraw(DeltaTime, nullptr, 0);
}

HRESULT FRenderingPipeline::PreDraw(float DeltaTime, ID3D12QueryHeap* TimestampHeap, UINT StartQuery,
	bool bRecordFrameDetails)
{
	bDrewDeferredLighting = false;
	if (FAILED(DeferredBuildResult))
	{
		return DeferredBuildResult;
	}
	if (DeferredLighting && !DirectXPipelineState.IsWireframe())
	{
		const HRESULT Targets = PrepareDeferredTargets();
		if (FAILED(Targets))
		{
			return Targets;
		}
	}
	RenderLayer.BeginSceneDrawStatistics(bRecordFrameDetails);
	const HRESULT Result = DirectXPipelineState.PreDraw(DeltaTime);
	if (FAILED(Result))
	{
		RenderLayer.EndSceneDrawStatistics();
		return Result;
	}
	if (TimestampHeap)
	{
		// The command list must be reset before recording the first GPU timestamp.
		GetGraphicsCommandList()->EndQuery(TimestampHeap, D3D12_QUERY_TYPE_TIMESTAMP, StartQuery);
	}
	const auto WriteFrameMarker = [&](EFrameGpuMarker Marker)
	{
		if (bRecordFrameDetails && TimestampHeap)
		{
			GetGraphicsCommandList()->EndQuery(TimestampHeap, D3D12_QUERY_TYPE_TIMESTAMP,
				StartQuery + static_cast<UINT>(Marker));
		}
	};
	GeometryMap.PreDraw(DeltaTime);
	RootSignature.PreDraw(DeltaTime);

	// guoyu:根签名绑定后再设置灯光、材质和纹理等资源，供后续绘制使用。
	GeometryMap.Draw(DeltaTime);

	// guoyu:SSAO 使用自己的绘制状态，返回主根签名后重新绑定场景资源。
	SSAO.Draw(DeltaTime);
	RootSignature.PreDraw(DeltaTime);
	GeometryMap.Draw(DeltaTime);

	//存储我们的SSAO到指定的buffer
	SSAO.SaveToSSAOBuffer();

	//主视口清除画布
	ClearMainSwapChainCanvas();

	// guoyu:先更新阴影和动态反射，再由主视口的场景绘制采样这些纹理。
	WriteFrameMarker(EFrameGpuMarker::ShadowsStart);
	GeometryMap.DynamicShadowCubeMap.PreDraw(DeltaTime);

	//渲染阴影
	GeometryMap.DrawShadow(DeltaTime);
	WriteFrameMarker(EFrameGpuMarker::ReflectionsStart);

	//动态反射
	if (DynamicCubeMap.HasDynamicReflectionMeshes())
	{
		DynamicCubeMap.PreDraw(DeltaTime);
	}

	WriteFrameMarker(EFrameGpuMarker::MainSceneStart);
	RenderLayer.PreDraw(DeltaTime);
	return S_OK;
}

void FRenderingPipeline::Draw(float DeltaTime)
{
	DrawScene(DeltaTime, true);
	DirectXPipelineState.Draw(DeltaTime);
}

void FRenderingPipeline::DrawScene(float DeltaTime, bool bDrawEditorLayers)
{	
	//主视口
	GeometryMap.DrawViewport(DeltaTime);

	// guoyu:离屏立方体贴图渲染结束后，恢复主场景的立方体贴图绑定。
	GeometryMap.DrawCubeMapTexture(DeltaTime);

	//各类层级
	RenderLayer.Draw(RENDERLAYER_BACKGROUND,DeltaTime);
	if (DeferredLighting && !DirectXPipelineState.IsWireframe())
	{
		DrawDeferredOpaque(DeltaTime);
	}
	else
	{
		RenderLayer.Draw(RENDERLAYER_OPAQUE, DeltaTime);
		RenderLayer.Draw(RENDERLAYER_SKINNED_OPAQUE, DeltaTime);
	}
	RenderLayer.Draw(RENDERLAYER_TRANSPARENT, DeltaTime);

	if (bDrawEditorLayers)
	{
		RenderLayer.Draw(RENDERLAYER_SELECT, DeltaTime);
		RenderLayer.Draw(RENDERLAYER_OPERATION_HANDLE_ROT_PLANE, DeltaTime);
		RenderLayer.Draw(RENDERLAYER_OPERATION_HANDLE, DeltaTime);
	}
}

void FRenderingPipeline::PostDraw(float DeltaTime)
{
	GeometryMap.PostDraw(DeltaTime);
	RenderLayer.PostDraw(DeltaTime);
	DirectXPipelineState.PostDraw(DeltaTime);
	RenderLayer.EndSceneDrawStatistics();
}
