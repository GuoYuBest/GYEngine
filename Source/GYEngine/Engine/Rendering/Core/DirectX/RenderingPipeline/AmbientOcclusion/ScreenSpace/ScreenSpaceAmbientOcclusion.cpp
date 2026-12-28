#include "ScreenSpaceAmbientOcclusion.h"
#include "SSAOType.h"
#include "../../../../../../Core/Viewport/ViewportInfo.h"
#include "../../RenderLayer/RenderLayerManage.h"
#include "../../../../../../Component/Mesh/Core/MeshComponentType.h"
#include "../../RenderTarget/BufferRenderTarget.h"
#include "../../RenderBuffer/DepthBuffer.h"
#include "../../Geometry/GeometryMap.h"
#include "../../../../../../Config/EngineRenderConfig.h"

FScreenSpaceAmbientOcclusion::FScreenSpaceAmbientOcclusion()
{
	RenderLayer = NULL;
	BlurRadius = 5.f;
}

void FScreenSpaceAmbientOcclusion::Initialize(
	FGeometryMap* InGeometryMap, 
	FDirectXPipelineState* InDirectXPipelineState,
	FRenderLayerManage* InRenderLayer)
{
	NormalBuffer.Initialize(InGeometryMap, InDirectXPipelineState, InRenderLayer);
	AmbientBuffer.Initialize(InGeometryMap, InDirectXPipelineState, InRenderLayer);
	NoiseBuffer.Initialize(InGeometryMap, InDirectXPipelineState, InRenderLayer);
	BilateralBlur.Initialize(InGeometryMap, InDirectXPipelineState, InRenderLayer);

	RenderLayer = InRenderLayer;
	GeometryMap = InGeometryMap;
}

void FScreenSpaceAmbientOcclusion::Initialize(int InWidth, int InHeight)
{
	NormalBuffer.Initialize(InWidth, InHeight);
	AmbientBuffer.Initialize(InWidth / 2.f, InHeight / 2.f);
	BilateralBlur.Initialize(InWidth / 2.f, InHeight / 2.f);
	NoiseBuffer.Initialize(InWidth, InHeight);
}

void FScreenSpaceAmbientOcclusion::OnResize(int InWidth, int InHeight)
{
	Initialize(InWidth, InHeight);

	BuildDescriptors();
}

void FScreenSpaceAmbientOcclusion::Draw(float DeltaTime)
{
	const auto* Config = FEngineRenderConfig::GetRenderConfig();
	if (Config->bEnableSSAO || Config->bEnableScreenSpaceReflections || Config->bEnableScreenSpaceIndirectLighting)
	{
		NormalBuffer.Draw(DeltaTime);
	}
	if (!Config->bEnableSSAO)
	{
		// The main pass still samples the ambient buffer.
		DrawSSAO(DeltaTime);
		return;
	}

	AmbientBuffer.Draw(DeltaTime);
	NoiseBuffer.Draw(DeltaTime);
	BilateralBlur.Draw(DeltaTime);

	CD3DX12_RESOURCE_BARRIER DepthReadBarrier = CD3DX12_RESOURCE_BARRIER::Transition(
		GetDepthStencilBuffer(),
		D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
	GetGraphicsCommandList()->ResourceBarrier(1, &DepthReadBarrier);

	//构建SSAO
	//设置根签名
	DirectXRootSignature.PreDraw(DeltaTime);

	//渲染资源
	DrawResources(DeltaTime);

	//渲染SSAO
	DrawSSAO(DeltaTime);

	//渲染模糊
	DrawBilateralBlur(DeltaTime);

	CD3DX12_RESOURCE_BARRIER DepthWriteBarrier = CD3DX12_RESOURCE_BARRIER::Transition(
		GetDepthStencilBuffer(),
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
	GetGraphicsCommandList()->ResourceBarrier(1, &DepthWriteBarrier);
}

void FScreenSpaceAmbientOcclusion::DrawSSAO(float DeltaTime)
{
	//主SSAO渲染
	if (FBufferRenderTarget* InRenderTarget = dynamic_cast<FBufferRenderTarget*>(AmbientBuffer.GetRenderTarget().get()))
	{
		//指向哪个资源 转换其状态
		CD3DX12_RESOURCE_BARRIER ResourceBarrierPresent = CD3DX12_RESOURCE_BARRIER::Transition(
			InRenderTarget->GetRenderTarget(),
			D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_RENDER_TARGET);
		GetGraphicsCommandList()->ResourceBarrier(1, &ResourceBarrierPresent);

		const float ClearColor[] = { 1.f,1.f,1.f,1.f };
		GetGraphicsCommandList()->ClearRenderTargetView(
			InRenderTarget->GetCPURenderTargetView(),
			ClearColor, 0, nullptr);

		if (FEngineRenderConfig::GetRenderConfig()->bEnableSSAO)
		{
			auto RenderTargetViewport = InRenderTarget->GetViewport();
			auto RenderTargetScissorRect = InRenderTarget->GetScissorRect();

			GetGraphicsCommandList()->RSSetViewports(1, &RenderTargetViewport);
			GetGraphicsCommandList()->RSSetScissorRects(1, &RenderTargetScissorRect);

			GetGraphicsCommandList()->OMSetRenderTargets(1,
				&InRenderTarget->GetCPURenderTargetView(),
				true, nullptr);

			//渲染SSAOPSO
			RenderLayer->Draw(RENDERLAYER_SSAO, DeltaTime);
		}

		CD3DX12_RESOURCE_BARRIER ResourceBarrierPresentRenderTarget = CD3DX12_RESOURCE_BARRIER::Transition(
			InRenderTarget->GetRenderTarget(),
			D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_GENERIC_READ);
		GetGraphicsCommandList()->ResourceBarrier(1, &ResourceBarrierPresentRenderTarget);
	}
}

void FScreenSpaceAmbientOcclusion::DrawBilateralBlur(float DeltaTime, UINT InDrawNum)
{
	for (size_t i = 0; i < InDrawNum; i++)
	{
		DrawBlurHorizontal(DeltaTime);
		DrawBlurVertical(DeltaTime);
	}
}

void FScreenSpaceAmbientOcclusion::DrawBlurHorizontal(float DeltaTime)
{
	DrawBlur(DeltaTime,true);
}

void FScreenSpaceAmbientOcclusion::DrawBlurVertical(float DeltaTime)
{
	DrawBlur(DeltaTime,false);
}

ID3D12Resource* FScreenSpaceAmbientOcclusion::GetDrawResources(bool bHorizontal)
{
	return bHorizontal ?
		BilateralBlur.GetRenderTarget()->GetRenderTarget():
		AmbientBuffer.GetRenderTarget()->GetRenderTarget();
}

CD3DX12_GPU_DESCRIPTOR_HANDLE* FScreenSpaceAmbientOcclusion::GetDrawSRVResources(bool bHorizontal)
{
	return bHorizontal ?
		&AmbientBuffer.GetRenderTarget()->GetGPUSRVOffset():
		&BilateralBlur.GetRenderTarget()->GetGPUSRVOffset();
}

CD3DX12_CPU_DESCRIPTOR_HANDLE* FScreenSpaceAmbientOcclusion::GetDrawRTVResources(bool bHorizontal)
{
	return bHorizontal ? 
		&BilateralBlur.GetRenderTarget()->GetCPURenderTargetView() :
		&AmbientBuffer.GetRenderTarget()->GetCPURenderTargetView();
}

void FScreenSpaceAmbientOcclusion::SetRoot32BitConstant(bool bHorizontal)
{
	GetGraphicsCommandList()->SetGraphicsRoot32BitConstant(Signature_SSAO_VerticalOrHorizontal, (UINT)bHorizontal, 0);
}

void FScreenSpaceAmbientOcclusion::DrawResources(float DeltaTime)
{
	//绑定SSAO常量缓冲区
	GetGraphicsCommandList()->SetGraphicsRootConstantBufferView(
		Signature_SSAO_Viewport,
		SSAOViewConstantBufferViews.GetBuffer()->GetGPUVirtualAddress());

	GetGraphicsCommandList()->SetGraphicsRoot32BitConstant(Signature_SSAO_VerticalOrHorizontal, 0, 0);

	GetGraphicsCommandList()->SetGraphicsRootConstantBufferView(
		Signature_SSAO_Blur,
		SSAOBlurConstantBufferParam.GetBuffer()->GetGPUVirtualAddress());

	//Nor
	if (std::shared_ptr<FRenderTarget> NormalRenderTarget = NormalBuffer.GetRenderTarget())
	{
		GetGraphicsCommandList()->SetGraphicsRootDescriptorTable(
			Signature_SSAO_Normal,
			NormalRenderTarget->GetGPUSRVOffset());
	}

	//深度
	GetGraphicsCommandList()->SetGraphicsRootDescriptorTable(
		Signature_SSAO_Depth,
		DepthBufferSRV);

	//Noise
	if (std::shared_ptr<FRenderTarget> NoiseRenderTarget = NoiseBuffer.GetRenderTarget())
	{
		GetGraphicsCommandList()->SetGraphicsRootDescriptorTable(
			Signature_SSAO_Noise,
			NoiseRenderTarget->GetGPUSRVOffset());
	}
}

void FScreenSpaceAmbientOcclusion::UpdateCalculations(float DeltaTime, const FViewportInfo& ViewportInfo)
{
	if (!FEngineRenderConfig::GetRenderConfig()->bEnableSSAO)
	{
		return;
	}

	NormalBuffer.UpdateCalculations(DeltaTime, ViewportInfo);
	AmbientBuffer.UpdateCalculations(DeltaTime, ViewportInfo);
	NoiseBuffer.UpdateCalculations(DeltaTime, ViewportInfo);
	BilateralBlur.UpdateCalculations(DeltaTime, ViewportInfo);

	DrawViewConstantBufferViews(DeltaTime, ViewportInfo);
	DrawBlurConstantBufferViews(DeltaTime, ViewportInfo);
}

void FScreenSpaceAmbientOcclusion::BuildBlurWeights(float InSigma, bool bReBuildBlurWeights)
{
	if (bReBuildBlurWeights)
	{
		BlurWeights.clear();
	}

	if (BlurWeights.size() == 0)
	{
		BlurRadius = ceil(InSigma * 2.f);

		BlurWeights.resize(2.f * BlurRadius + 1);

		float Len = 2.f * pow(InSigma, 2);
		float Weights = 0.f;
		for (int i = -BlurRadius;i<= BlurRadius; ++i)
		{
			float Value = (float)i;
			BlurWeights[i + BlurRadius] = expf(-pow(Value, 2) / Len);
			Weights += BlurWeights[i + BlurRadius];
		}

		//将权重值 映射到 0 - 1
		for (int i = 0; i < BlurWeights.size(); i++)
		{
			BlurWeights[i] /= Weights;
		}
	}
}

void FScreenSpaceAmbientOcclusion::DrawViewConstantBufferViews(float DeltaTime, const FViewportInfo& ViewportInfo)
{
	FSSAOViewportTransformation SSAOViewportTransformation;

	//逆矩阵
	XMMATRIX ProjectMatrixRIX = XMLoadFloat4x4(&ViewportInfo.ProjectMatrix);

	XMVECTOR ProjectDeterminant = XMMatrixDeterminant(ProjectMatrixRIX);
	XMMATRIX InversiveProjectionMatrixRIX = XMMatrixInverse(&ProjectDeterminant, ProjectMatrixRIX);
	XMStoreFloat4x4(&SSAOViewportTransformation.InversiveProjectionMatrix, XMMatrixTranspose(InversiveProjectionMatrixRIX));
	XMStoreFloat4x4(&SSAOViewportTransformation.ProjectionMatrix, XMMatrixTranspose(ProjectMatrixRIX));
	XMStoreFloat4x4(&SSAOViewportTransformation.ViewMatrix, XMMatrixTranspose(XMLoadFloat4x4(&ViewportInfo.ViewMatrix)));
	
	//纹理空间
	//[-1.1] =>[0,1] 
	XMMATRIX HalLambertMatrix(
		0.5f, 0.0f, 0.0f, 0.0f,
		0.0f, -0.5f, 0.0f, 0.0f,
		0.0f, 0.0f, 1.0f, 0.0f,
		0.5f, 0.5f, 0.0f, 1.0f);

	XMMATRIX TexProjectionMatrixRIX = XMMatrixMultiply(ProjectMatrixRIX, HalLambertMatrix);
	XMStoreFloat4x4(&SSAOViewportTransformation.TexProjectionMatrix, XMMatrixTranspose(TexProjectionMatrixRIX));

	SSAOViewportTransformation.OcclusionRadius = 0.5f;
	SSAOViewportTransformation.OcclusionStart = 0.2f;
	SSAOViewportTransformation.OcclusionEnd = 2.0f;
	SSAOViewportTransformation.ObscurationThreshold = 0.05f;

	//存储随机向量
	SampleVolumeBuffer.Update(SSAOViewportTransformation.SampleVolumeBuffer);

	//上传
	SSAOViewConstantBufferViews.Update(0,&SSAOViewportTransformation);
}

void FScreenSpaceAmbientOcclusion::DrawBlurConstantBufferViews(float DeltaTime, const FViewportInfo& ViewportInfo)
{
	FSSAOBlurParam SSAOBlurParam;
	SSAOBlurParam.BlurWeights[0] = XMFLOAT4(&BlurWeights[0]);
	SSAOBlurParam.BlurWeights[1] = XMFLOAT4(&BlurWeights[4]);
	// The radius-five kernel contains eleven weights; the last float is HLSL padding.
	SSAOBlurParam.BlurWeights[2] = XMFLOAT4(BlurWeights[8], BlurWeights[9], BlurWeights[10], 0.f);

	SSAOBlurParam.InversionSize = XMFLOAT2(1.f / BilateralBlur.GetWidth(), 1.f / BilateralBlur.GetHeight());
	SSAOBlurParam.BlurRadius = BlurRadius;

	SSAOBlurConstantBufferParam.Update(0, &SSAOBlurParam);
}

void FScreenSpaceAmbientOcclusion::BuildDescriptors()
{
	if (GeometryMap && RenderLayer)
	{
		//保证CPU GPU SRV
		BuildDepthBuffer();

		NormalBuffer.SetSRVOffset(GetNormalBufferSRVOffset());
		NormalBuffer.SetRTVOffset(GetNormalBufferRTVOffset());
		NormalBuffer.BuildDescriptors();
		NormalBuffer.BuildRenderTargetRTV();
		NormalBuffer.BuildSRVDescriptors();
		NormalBuffer.BuildRTVDescriptors();

		NoiseBuffer.SetSRVOffset(GetNoiseBufferSRVOffset());
		NoiseBuffer.BuildDescriptors();
		NoiseBuffer.BuildRenderTargetRTV();
		NoiseBuffer.BuildSRVDescriptors();
		NoiseBuffer.BuildRTVDescriptors();

		AmbientBuffer.SetSRVOffset(GetAmbientBufferSRVOffset());
		AmbientBuffer.SetRTVOffset(GetAmbientBufferRTVOffset());
		AmbientBuffer.BuildDescriptors();
		AmbientBuffer.BuildRenderTargetRTV();
		AmbientBuffer.BuildSRVDescriptors();
		AmbientBuffer.BuildRTVDescriptors();

		//初始化双边模糊
		BilateralBlur.SetSRVOffset(GetBilateralBlurSRVOffset());
		BilateralBlur.SetRTVOffset(GetBilateralBlurRTVOffset());
		BilateralBlur.BuildDescriptors();
		BilateralBlur.BuildRenderTargetRTV();
		BilateralBlur.BuildSRVDescriptors();
		BilateralBlur.BuildRTVDescriptors();
	}
}

void FScreenSpaceAmbientOcclusion::Build()
{
	//构建根签名
	DirectXRootSignature.BuildRootSignature();

	//构建SSAOView常量缓冲区
	BuildSSAOViewConstantBuffer();

	//构建模糊常量缓冲区
	BuildSSAOBlurParamConstantBuffer();

	//绑定BuildPSO
	BindBuildPSO();

	//构建模糊权重
	BuildBlurWeights(2.5f);
}

void FScreenSpaceAmbientOcclusion::BindBuildPSO()
{
	if (RenderLayer)
	{
		if (std::shared_ptr<FRenderLayer> SSAOLayer = RenderLayer->FindByRenderLayer(EMeshRenderLayerType::RENDERLAYER_SSAO))
		{
			SSAOLayer->BuildPSODelegate.Bind(this,&FScreenSpaceAmbientOcclusion::BuildPSO);
		}

		if (std::shared_ptr<FRenderLayer> SSAOLayer = RenderLayer->FindByRenderLayer(EMeshRenderLayerType::RENDERLAYER_SSAO_BILATERAL_BLUR))
		{
			SSAOLayer->BuildPSODelegate.Bind(this, &FScreenSpaceAmbientOcclusion::BuildPSO);
		}
	}
}

void FScreenSpaceAmbientOcclusion::BuildPSO(D3D12_GRAPHICS_PIPELINE_STATE_DESC& OutPSODesc)
{
	OutPSODesc.pRootSignature = DirectXRootSignature.GetRootSignature();
}

void FScreenSpaceAmbientOcclusion::BuildSSAOViewConstantBuffer()
{
	//FSSAOViewportTransformation
	//创建常量缓冲区
	SSAOViewConstantBufferViews.CreateConstant(sizeof(FSSAOViewportTransformation),1);
}

void FScreenSpaceAmbientOcclusion::BuildSSAOBlurParamConstantBuffer()
{
	SSAOBlurConstantBufferParam.CreateConstant(sizeof(FSSAOBlurParam), 1);
}

void FScreenSpaceAmbientOcclusion::SaveToSSAOBuffer()
{

	//SSAO渲染到buffer
	GetGraphicsCommandList()->SetGraphicsRootDescriptorTable(
		Signature_SSAO,
		AmbientBuffer.GetRenderTarget()->GetGPUSRVOffset());
}

void FScreenSpaceAmbientOcclusion::BuildDepthBuffer()
{
	const int DescriptorSize = GetDescriptorHandleIncrementSizeByCBV_SRV_UAV();
	const int Offset = GetDepthBufferSRVOffset();
	auto* Heap = GeometryMap->GetHeap();
	const CD3DX12_CPU_DESCRIPTOR_HANDLE CpuDescriptor(Heap->GetCPUDescriptorHandleForHeapStart(), Offset, DescriptorSize);
	DepthBufferSRV = CD3DX12_GPU_DESCRIPTOR_HANDLE(Heap->GetGPUDescriptorHandleForHeapStart(), Offset, DescriptorSize);

	DepthBuffer::CreateDepthBufferSRV(
		GetD3D12Device().Get(),
		GetDepthStencilBuffer(), CpuDescriptor);
}

void FScreenSpaceAmbientOcclusion::DrawBlur(float DeltaTime, bool bHorizontal)
{
	//1.资源
	//2.谁的SRV
	//3.RTV

	//通知Shader那边
	SetRoot32BitConstant(bHorizontal);

	ID3D12Resource* InDrawResources = GetDrawResources(bHorizontal);
	CD3DX12_CPU_DESCRIPTOR_HANDLE* InDrawResourcesRTV = GetDrawRTVResources(bHorizontal);

	//指向哪个资源 转换其状态
	CD3DX12_RESOURCE_BARRIER ResourceBarrierPresent = CD3DX12_RESOURCE_BARRIER::Transition(
		InDrawResources,
		D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_RENDER_TARGET);
	GetGraphicsCommandList()->ResourceBarrier(1, &ResourceBarrierPresent);

	const float ClearColor[] = { 1.f,1.f,1.f,1.f };
	GetGraphicsCommandList()->ClearRenderTargetView(
		*InDrawResourcesRTV,
		ClearColor, 0, nullptr);

	GetGraphicsCommandList()->OMSetRenderTargets(1,
		InDrawResourcesRTV,
		true, nullptr);

	//绑定接受的缓冲区
	GetGraphicsCommandList()->SetGraphicsRootDescriptorTable(
		Signature_SSAO_Accept,
		*GetDrawSRVResources(bHorizontal));

	//渲染SSAOPSO
	RenderLayer->Draw(RENDERLAYER_SSAO_BILATERAL_BLUR, DeltaTime);

	CD3DX12_RESOURCE_BARRIER ResourceBarrierPresentRenderTarget = CD3DX12_RESOURCE_BARRIER::Transition(
		InDrawResources,
		D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_GENERIC_READ);
	GetGraphicsCommandList()->ResourceBarrier(1, &ResourceBarrierPresentRenderTarget);
}

UINT FScreenSpaceAmbientOcclusion::GetDepthBufferSRVOffset() const
{
	return	GeometryMap->GetDrawTexture2DResourcesNumber() + //Texture2D
			GeometryMap->GetDrawCubeMapResourcesNumber() + //静态Cube贴图 背景 天空球
			1 + //动态Cube贴图 反射
			1 + //Shadow 直射灯 聚光灯 Shadow
			1 + //ShadowCubeMap 点光源的 Shadow
			1;  //Nor
}

UINT FScreenSpaceAmbientOcclusion::GetNormalBufferSRVOffset() const
{
	return  GeometryMap->GetDrawTexture2DResourcesNumber() + //Texture2D
			GeometryMap->GetDrawCubeMapResourcesNumber() + //静态Cube贴图 背景 天空球
			1 + //动态Cube贴图 反射
			1 + //Shadow 直射灯 聚光灯 Shadow
			1; //ShadowCubeMap 点光源的 Shadow
}

UINT FScreenSpaceAmbientOcclusion::GetNormalBufferRTVOffset() const
{
	return	FEngineRenderConfig::GetRenderConfig()->SwapChainCount +//交换链
			6 +//反射的CubeMap RTV
			6; //ShadowCubeMap RTV Point Light
}

UINT FScreenSpaceAmbientOcclusion::GetNoiseBufferSRVOffset() const
{
	return  GeometryMap->GetDrawTexture2DResourcesNumber() + //Texture2D
			GeometryMap->GetDrawCubeMapResourcesNumber() + //静态Cube贴图 背景 天空球
			1 + //动态Cube贴图 反射
			1 + //Shadow 直射灯 聚光灯 Shadow
			1 + //ShadowCubeMap 点光源的 Shadow
			1 + //法线
			1; //深度 
}

UINT FScreenSpaceAmbientOcclusion::GetAmbientBufferSRVOffset() const
{
	return	GeometryMap->GetDrawTexture2DResourcesNumber() + //Texture2D
			GeometryMap->GetDrawCubeMapResourcesNumber() + //静态Cube贴图 背景 天空球
			1 + //动态Cube贴图 反射
			1 + //Shadow 直射灯 聚光灯 Shadow
			1 + //ShadowCubeMap 点光源的 Shadow
			1 + //法线
			1 + //深度 
			1;  //Noise图
}

UINT FScreenSpaceAmbientOcclusion::GetAmbientBufferRTVOffset() const
{
	return  FEngineRenderConfig::GetRenderConfig()->SwapChainCount +//交换链
			6 +//反射的CubeMap RTV
			6 +//ShadowCubeMap RTV Point Light
			1; //法线
}

UINT FScreenSpaceAmbientOcclusion::GetBilateralBlurSRVOffset() const
{
	return	GeometryMap->GetDrawTexture2DResourcesNumber() + //Texture2D
			GeometryMap->GetDrawCubeMapResourcesNumber() + //静态Cube贴图 背景 天空球
			1 + //动态Cube贴图 反射
			1 + //Shadow 直射灯 聚光灯 Shadow
			1 + //ShadowCubeMap 点光源的 Shadow
			1 + //法线
			1 + //深度 
			1 + //Noise图
			1;  //SSAO
}

UINT FScreenSpaceAmbientOcclusion::GetBilateralBlurRTVOffset() const
{
	return  FEngineRenderConfig::GetRenderConfig()->SwapChainCount +//交换链
			6 +//反射的CubeMap RTV
			6 +//ShadowCubeMap RTV Point Light
			1 +//法线
			1; //SSAO
}
