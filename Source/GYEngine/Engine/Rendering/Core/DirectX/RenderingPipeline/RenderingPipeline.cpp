#include "RenderingPipeline.h"
#include "../../../../Component/Mesh/Core/MeshComponentType.h"
#include "../../../../Config/EngineRenderConfig.h"

FRenderingPipeline::FRenderingPipeline()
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
	GeometryMap.BuildDescriptorHeap();

	SSAO.BuildDescriptors();

	//初始化我们的UI管线
	UIPipeline.Initialize(
		GeometryMap.GetHeap(),
		GeometryMap.GetDrawTexture2DResourcesNumber() + //Texture2D
		GeometryMap.GetDrawCubeMapResourcesNumber() + //静态Cube贴图
		1 + //动态Cube贴图
		1 + //Shadow
		1);//ShadowCubeMap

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
}

void FRenderingPipeline::PreDraw(float DeltaTime)
{
	PreDraw(DeltaTime, nullptr, 0);
}

HRESULT FRenderingPipeline::PreDraw(float DeltaTime, ID3D12QueryHeap* TimestampHeap, UINT StartQuery,
	bool bRecordFrameDetails)
{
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
	DrawScene(DeltaTime);
	DirectXPipelineState.Draw(DeltaTime);
}

void FRenderingPipeline::DrawScene(float DeltaTime)
{	
	//主视口
	GeometryMap.DrawViewport(DeltaTime);

	// guoyu:离屏立方体贴图渲染结束后，恢复主场景的立方体贴图绑定。
	GeometryMap.DrawCubeMapTexture(DeltaTime);

	//各类层级
	RenderLayer.Draw(RENDERLAYER_BACKGROUND,DeltaTime);
	RenderLayer.Draw(RENDERLAYER_OPAQUE, DeltaTime);
	RenderLayer.Draw(RENDERLAYER_SKINNED_OPAQUE, DeltaTime);//渲染动画层
	RenderLayer.Draw(RENDERLAYER_TRANSPARENT, DeltaTime);

	//渲染选择层
	RenderLayer.Draw(RENDERLAYER_SELECT, DeltaTime);
	
	//渲染旋转面片
	RenderLayer.Draw(RENDERLAYER_OPERATION_HANDLE_ROT_PLANE, DeltaTime);

	//渲染操作手柄
	RenderLayer.Draw(RENDERLAYER_OPERATION_HANDLE, DeltaTime);

}

void FRenderingPipeline::PostDraw(float DeltaTime)
{
	GeometryMap.PostDraw(DeltaTime);
	RenderLayer.PostDraw(DeltaTime);
	DirectXPipelineState.PostDraw(DeltaTime);
	RenderLayer.EndSceneDrawStatistics();
}

void FRenderingPipeline::DrawEditor(float DeltaTime, D3D12_CPU_DESCRIPTOR_HANDLE EditorTarget)
{
	// guoyu:色调映射绑定了独立描述符堆，界面绘制前恢复字体所在的堆。
	ID3D12DescriptorHeap* Heap = GeometryMap.GetHeap();
	GetGraphicsCommandList()->SetDescriptorHeaps(1, &Heap);
	UIPipeline.Draw(DeltaTime, EditorTarget);
}
