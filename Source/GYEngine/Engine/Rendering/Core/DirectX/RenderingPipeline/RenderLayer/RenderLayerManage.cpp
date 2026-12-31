#include "RenderLayerManage.h"
#include "RenderLayer/AlphaTestRenderLayer.h"
#include "RenderLayer/OpaqueRenderLayer.h"
#include "RenderLayer/TransparentRenderLayer.h"
#include "RenderLayer/BackgroundRenderLayer.h"
#include "RenderLayer/OpaqueReflectorRenderLayer.h"
#include "RenderLayer/OpaqueShadowRenderLayer.h"
#include "RenderLayer/OpaqueSkinnedRenderLayer.h"
#include "../../../../../Component/Mesh/Core/MeshComponentType.h"
#include "../../../../../Component/Mesh/Core/MeshComponent.h"
#include "../Geometry/GeometryMap.h"
#include "../Geometry/RenderingData.h"
#include "../../../../../Actor/Core/ActorObject.h"
#include "../RenderLayer/BufferRenderLayer/NormalBufferRenderLayer.h"
#include "RenderLayer/SSAORenderLayer.h"
#include "RenderLayer/SSAOBilateralRenderLayer.h"

#if EDITOR_ENGINE
#include "RenderLayer/OperationHandleRenderLayer.h"
#include "RenderLayer/OperationHandleRotPlaneRenderLayer.h"
#include "RenderLayer/SelectRenderLayer.h"
#endif

FRenderLayerManage::FRenderLayerManage()
{
#if EDITOR_ENGINE
	CreateRenderLayer<FOperationHandleRenderLayer>();
#endif
	
	CreateRenderLayer<FOpaqueSkinnedRenderLayer>();
#if EDITOR_ENGINE
	CreateRenderLayer<FOperationHandleRotPlaneRenderLayer>();
#endif
	CreateRenderLayer<FSSAOBilateralRenderLayer>();
	CreateRenderLayer<FSSAORenderLayer>();
	CreateRenderLayer<FNormalBufferRenderLayer>();
#if EDITOR_ENGINE
	CreateRenderLayer<FSelectRenderLayer>();
#endif
	CreateRenderLayer<FOpaqueShadowRenderLayer>();
	CreateRenderLayer<FBackgroundRenderLayer>();
	CreateRenderLayer<FOpaqueRenderLayer>();
	CreateRenderLayer<FTransparentRenderLayer>();
	CreateRenderLayer<FOpaqueReflectorRenderLayer>();
}

void FRenderLayerManage::Initialize(FGeometryMap* InGeometryMap, FDirectXPipelineState* InDirectXPipelineState)
{
	for (auto &Tmp : RenderLayers)
	{
		Tmp->RenderLayerManage = this;
		Tmp->Initialize(InGeometryMap, InDirectXPipelineState);
	}
}

void FRenderLayerManage::BeginSceneDrawStatistics(bool bEnabled)
{
	SceneDrawStatistics = {};
	DeferredGeometryDrawCalls = 0;
	bRecordSceneDrawStatistics = bEnabled;
}

void FRenderLayerManage::EndSceneDrawStatistics()
{
	bRecordSceneDrawStatistics = false;
}

void FRenderLayerManage::RecordDrawCall(UINT TriangleCount)
{
	if (bRecordSceneDrawStatistics)
	{
		++SceneDrawStatistics.DrawCalls;
		SceneDrawStatistics.Triangles += TriangleCount;
	}
}

void FRenderLayerManage::UpdateCalculations(float DeltaTime, const FViewportInfo& ViewportInfo)
{
	for (auto& Tmp : RenderLayers)
	{
		Tmp->UpdateCalculations(DeltaTime,ViewportInfo);
	}
}

void FRenderLayerManage::OnResize(int InWidth, int InHeight)
{
}

void FRenderLayerManage::BuildPSO()
{
	for (auto& Tmp : RenderLayers)
	{
		Tmp->BuildPSO();
	}
}

#if EDITOR_ENGINE
void FRenderLayerManage::HighlightDisplayObject(GActorObject* InObject)
{
	Clear(EMeshRenderLayerType::RENDERLAYER_SELECT);
	if (!InObject)
	{
		return;
	}

	FGeometry::FindRenderingDatas(
	[&](std::shared_ptr<FRenderingData>& InRender)->EFindValueType
	{
		if (InRender->Mesh->GetOuter() == InObject && InRender->Mesh->IsVisible() &&
			InRender->Mesh->GetRenderLayerType() != RENDERLAYER_BACKGROUND)
		{
			Add(EMeshRenderLayerType::RENDERLAYER_SELECT, InRender);
		}

		return EFindValueType::TYPE_IN_PROGRAM;
	});
}

void FRenderLayerManage::HighlightDisplayObject(std::weak_ptr<FRenderingData> RenderingData)
{
	Clear(EMeshRenderLayerType::RENDERLAYER_SELECT);
	if (!RenderingData.expired())
	{
		Add(EMeshRenderLayerType::RENDERLAYER_SELECT, RenderingData);
	}
}

void FRenderLayerManage::HighlightDisplayObject(CComponent* InComponent)
{
	if (CMeshComponent* InMeshComponent = dynamic_cast<CMeshComponent*>(InComponent))
	{
		FGeometry::FindRenderingDatas(
		[&](std::shared_ptr<FRenderingData>& InRender)->EFindValueType
		{
			if (InRender->Mesh == InMeshComponent)
			{
				HighlightDisplayObject(InRender);
				return EFindValueType::TYPE_COMPLETE;
			}

			return EFindValueType::TYPE_IN_PROGRAM;
		});
	}
}

#endif

void FRenderLayerManage::Sort()
{
	auto CompRenderLayer = 
	[&](const std::shared_ptr<FRenderLayer> &InA,const std::shared_ptr<FRenderLayer> &InB)->bool
	{
		return InA->GetRenderPriority() < InB->GetRenderPriority();
	};

	std::sort(RenderLayers.begin(), RenderLayers.end(),CompRenderLayer);
}

void FRenderLayerManage::ResetPSO(int InLayer)
{
	if (auto InRenderLayer = FindByRenderLayer(InLayer))
	{
		InRenderLayer->ResetPSO();
	}
}

void FRenderLayerManage::ResetPSO(int InLayer, EPipelineState InPipelineState)
{
	if (auto InRenderLayer = FindByRenderLayer(InLayer))
	{
		InRenderLayer->ResetPSO(InPipelineState);
	}
}

void FRenderLayerManage::DrawMesh(float DeltaTime, int InLayer, ERenderingConditions RC)
{
	if (auto InRenderLayer = FindByRenderLayer(InLayer))
	{
		InRenderLayer->DrawMesh(DeltaTime, RC);
	}
}

std::shared_ptr<FRenderLayer> FRenderLayerManage::FindByRenderLayer(int InRenderLayer)
{
	for (auto &Tmp : RenderLayers)
	{
		if (Tmp->GetRenderLayerType() == InRenderLayer)
		{
			return Tmp;
		}
	}

	return NULL;
}

void FRenderLayerManage::Add(int InLayer, std::weak_ptr<FRenderingData> InRenderingData)
{
	if (auto Layer = FindByRenderLayer(InLayer))
	{
		Layer->Add(InRenderingData);
	}
}

void FRenderLayerManage::Remove(int InLayer, std::weak_ptr<FRenderingData> InRenderingData)
{
	if (auto Layer = FindByRenderLayer(InLayer))
	{
		Layer->Remove(InRenderingData);
	}
}

void FRenderLayerManage::Clear(int InLayer)
{
	if (auto Layer = FindByRenderLayer(InLayer))
	{
		Layer->Clear();
	}
}

void FRenderLayerManage::PreDraw(float DeltaTime)
{
	for (auto& Tmp : RenderLayers)
	{
		Tmp->PreDraw(DeltaTime);
	}
}

void FRenderLayerManage::Draw(float DeltaTime)
{
	for (auto& Tmp : RenderLayers)
	{
		Tmp->Draw(DeltaTime);
	}
}

void FRenderLayerManage::PostDraw(float DeltaTime)
{
	for (auto& Tmp : RenderLayers)
	{
		Tmp->PostDraw(DeltaTime);
	}
}

void FRenderLayerManage::Draw(int InLayer, float DeltaTime)
{
	if (auto InRenderLayer = FindByRenderLayer(InLayer))
	{
		InRenderLayer->Draw(DeltaTime);
	}
}

void FRenderLayerManage::FindObjectDraw(float DeltaTime, int InLayer, const CMeshComponent* InKey)
{
	if (auto InRenderLayer = FindByRenderLayer(InLayer))
	{
		InRenderLayer->FindObjectDraw(DeltaTime, InKey);		
	}
}
