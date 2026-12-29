#include "DynamicReflectionCubeMap.h"
#include "../../Geometry/GeometryMap.h"
#include "../../PipelineState/DirectXPipelineState.h"
#include "../../../.././../../Core/Viewport/ClientViewport.h"
#include "../../RenderLayer/RenderLayerManage.h"
#include "../../../../../../Config/EngineRenderConfig.h"
#include "../../../../../../Component/Mesh/Core/MeshComponentType.h"
#include "../../../../../../Component/Mesh/Core/MeshComponent.h"
#include "../../RootSignature/DirectXRootSignatureType.h"

FDynamicReflectionCubeMap::FDynamicReflectionCubeMap()
	:Super()
{

}

void FDynamicReflectionCubeMap::OnResize(int InWidth, int InHeight)
{

}

void FDynamicReflectionCubeMap::UpdateCalculations(float DeltaTime, const FViewportInfo& ViewportInfo)
{
	if (CubeMapViewport.size() == 6)
	{
		for (int i = 0; i < GeometryMap->GetDynamicReflectionMeshComponentsSize(); i++)
		{
			CMeshComponent* Tmp = GeometryMap->GetDynamicReflectionMeshComponents(i);
			XMFLOAT3 F3 = Tmp->GetPosition();
			SetViewportPosition(fvector_3d(F3.x, F3.y, F3.z));

			for (size_t j = 0; j < 6; j++)
			{
				FViewportInfo MyViewportInfo;

				XMFLOAT3 ViewPosition = CubeMapViewport[j]->GetPosition();
				MyViewportInfo.ViewPosition = XMFLOAT4(ViewPosition.x, ViewPosition.y, ViewPosition.z, 1.f);
				MyViewportInfo.ViewMatrix = CubeMapViewport[j]->ViewMatrix;
				MyViewportInfo.ProjectMatrix = CubeMapViewport[j]->ProjectMatrix;

				GeometryMap->UpdateViewportConstants(DeltaTime, MyViewportInfo,
					j + i * 6 +//给动态摄像机
					1);//给主视口
			}
		}
	}
}

void FDynamicReflectionCubeMap::Initialize(
	FGeometryMap* InGeometryMap,
	FDirectXPipelineState* InDirectXPipelineState,
	FRenderLayerManage* InRenderLayer)
{
	Super::Initialize(InGeometryMap, InDirectXPipelineState, InRenderLayer);
}

void FDynamicReflectionCubeMap::PreDraw(float DeltaTime)
{
	if (FCubeMapRenderTarget* InRenderTarget = dynamic_cast<FCubeMapRenderTarget*>(RenderTarget.get()))
	{
		// guoyu:捕获反射时采样天空贴图，避免同时读写正在绘制的反射资源。
		GeometryMap->DrawCubeMapTexture(DeltaTime);
		for (int j = 0; j < GeometryMap->GetDynamicReflectionMeshComponentsSize(); j++)
		{
			//指向哪个资源 转换其状态
			CD3DX12_RESOURCE_BARRIER ResourceBarrierPresent = CD3DX12_RESOURCE_BARRIER::Transition(
				InRenderTarget->GetRenderTarget(),
				D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_RENDER_TARGET);

			GetGraphicsCommandList()->ResourceBarrier(1, &ResourceBarrierPresent);

			//需要每帧执行
			//绑定矩形框
			auto RenderTargetViewport = InRenderTarget->GetViewport();
			auto RenderTargetScissorRect = InRenderTarget->GetScissorRect();
			GetGraphicsCommandList()->RSSetViewports(1, &RenderTargetViewport);
			GetGraphicsCommandList()->RSSetScissorRects(1, &RenderTargetScissorRect);

			UINT CBVSize = GeometryMap->GetViewportConstantBufferByteSize();
			for (size_t i = 0; i < 6; i++)
			{
				//清除画布
				GetGraphicsCommandList()->ClearRenderTargetView(
					InRenderTarget->GetCPURenderTargetView(i),
					DirectX::Colors::Black,
					0, nullptr);

				//清除深度模板缓冲区
				GetGraphicsCommandList()->ClearDepthStencilView(
					DSVDes,
					D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL,
					1.f, 0, 0, NULL);

				//输出的合并阶段
				GetGraphicsCommandList()->OMSetRenderTargets(1,
					&InRenderTarget->GetCPURenderTargetView(i),
					true,
					&DSVDes);

				//更新6个摄像机 绑定6个摄像机
				auto ViewprotAddr = GeometryMap->GetViewportGPUVirtualAddress();
				ViewprotAddr += (
					1 + //主摄像机
					i + j * 6 //
					) * CBVSize;

				GetGraphicsCommandList()->SetGraphicsRootConstantBufferView(Signature_Viewport, ViewprotAddr);

				//各类层级渲染
				RenderLayer->Draw(RENDERLAYER_BACKGROUND, DeltaTime);
				RenderLayer->Draw(RENDERLAYER_OPAQUE, DeltaTime);
				RenderLayer->Draw(RENDERLAYER_SKINNED_OPAQUE, DeltaTime);//渲染动画层
				RenderLayer->Draw(RENDERLAYER_TRANSPARENT, DeltaTime);
			}

			CD3DX12_RESOURCE_BARRIER ResourceBarrierPresentRenderTarget = CD3DX12_RESOURCE_BARRIER::Transition(
				RenderTarget->GetRenderTarget(),
				D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_GENERIC_READ);

			GetGraphicsCommandList()->ResourceBarrier(1, &ResourceBarrierPresentRenderTarget);

			StartSetMainViewportRenderTarget();

			//主视口
			GeometryMap->DrawViewport(DeltaTime);

			//更新CubeMap
			GetGraphicsCommandList()->SetGraphicsRootDescriptorTable(Signature_CubeMapTexture, InRenderTarget->GetGPUSRVOffset());
			// The capture already includes the scene's skylight and direct lights.
			const struct
			{
				UINT UsePrecomputed;
				float SkyLightIntensity;
			} EnvironmentConstants = { 0, 1.f };
			static_assert(sizeof(EnvironmentConstants) == 2 * sizeof(UINT));
			GetGraphicsCommandList()->SetGraphicsRoot32BitConstants(Signature_UsePrecomputedEnvironment, 2,
				&EnvironmentConstants, 0);

			Draw(DeltaTime);

			RenderLayer->FindObjectDraw(
				DeltaTime,
				RENDERLAYER_OPAQUE_REFLECTOR,
				GeometryMap->GetDynamicReflectionMeshComponents(j));

			//重置CubeMap
			GeometryMap->DrawCubeMapTexture(DeltaTime);
		}
	}
}

void FDynamicReflectionCubeMap::Draw(float DeltaTime)
{

}

bool FDynamicReflectionCubeMap::HasDynamicReflectionMeshes()
{
	return GeometryMap->GetDynamicReflectionViewportNum() > 0;
}

void FDynamicReflectionCubeMap::BuildDepthStencilDescriptor()
{
	UINT DescriptorHandleIncrementSize = GetD3D12Device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);

	DSVDes = CD3DX12_CPU_DESCRIPTOR_HANDLE(
		GetDSVHeap()->GetCPUDescriptorHandleForHeapStart(),
		1,
		DescriptorHandleIncrementSize);
}

void FDynamicReflectionCubeMap::BuildRenderTargetRTV()
{
	UINT RTVDescriptorSize = GetDescriptorHandleIncrementSizeByRTV();

	//RTV的起始
	auto RTVDesHeapStart = GetRTVHeap()->GetCPUDescriptorHandleForHeapStart();

	if (FCubeMapRenderTarget* InRenderTarget = dynamic_cast<FCubeMapRenderTarget*>(RenderTarget.get()))
	{
		//偏移的地址记录
		for (size_t i = 0; i < 6; i++)
		{
			InRenderTarget->GetCPURenderTargetView(i) = CD3DX12_CPU_DESCRIPTOR_HANDLE(
				RTVDesHeapStart,
				FEngineRenderConfig::GetRenderConfig()->SwapChainCount + i,
				RTVDescriptorSize);
		}
	}
}

void FDynamicReflectionCubeMap::BuildRenderTargetSRV()
{
	UINT CBVDescriptorSize = GetDescriptorHandleIncrementSizeByCBV_SRV_UAV();

	auto CPUSRVDesHeapStart = GeometryMap->GetHeap()->GetCPUDescriptorHandleForHeapStart();
	auto GPUSRVDesHeapStart = GeometryMap->GetHeap()->GetGPUDescriptorHandleForHeapStart();

	int InOffset = 
		GeometryMap->GetDrawTexture2DResourcesNumber() +
		GeometryMap->GetDrawCubeMapResourcesNumber();

	if (FCubeMapRenderTarget* InRenderTarget = dynamic_cast<FCubeMapRenderTarget*>(RenderTarget.get()))
	{
		InRenderTarget->GetCPUSRVOffset() =
			CD3DX12_CPU_DESCRIPTOR_HANDLE(CPUSRVDesHeapStart,
				InOffset,
				CBVDescriptorSize);

		InRenderTarget->GetGPUSRVOffset() =
			CD3DX12_GPU_DESCRIPTOR_HANDLE(GPUSRVDesHeapStart,
				InOffset,
				CBVDescriptorSize);
	}
}
