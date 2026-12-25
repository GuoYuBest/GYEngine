#include "CollisionSceneQuery.h"
#include "../Rendering/Core/DirectX/RenderingPipeline/Geometry/GeometryMap.h"
#include "../Component/Mesh/Core/MeshComponent.h"
#include "../Actor/Core/ActorObject.h"

#include <cfloat>
#include <cmath>

namespace
{
	float TransformRayToMesh(
		const FRenderingData& InRenderingData,
		const XMVECTOR& WorldOrigin,
		const XMVECTOR& WorldDirection,
		XMVECTOR& OutLocalOrigin,
		XMVECTOR& OutLocalDirection)
	{
		const XMMATRIX WorldMatrix = XMLoadFloat4x4(&InRenderingData.WorldMatrix);
		const XMMATRIX WorldToLocal = XMMatrixInverse(nullptr, WorldMatrix);
		const XMVECTOR ScaledDirection = XMVector3TransformNormal(WorldDirection, WorldToLocal);
		const float LocalDirectionLength = XMVectorGetX(XMVector3Length(ScaledDirection));
		if (!(LocalDirectionLength > 0.f && std::isfinite(LocalDirectionLength)))
		{
			return 0.f;
		}

		OutLocalOrigin = XMVector3TransformCoord(WorldOrigin, WorldToLocal);
		OutLocalDirection = XMVectorScale(ScaledDirection, 1.f / LocalDirectionLength);
		return LocalDirectionLength;
	}

	template<class T>
	void FindClosestTriangle(
		const FRenderingData& InRenderingData,
		const FMeshData<T>& InMeshData,
		const XMVECTOR& LocalOrigin,
		const XMVECTOR& LocalDirection,
		float& ClosestLocalDistance)
	{
		const size_t VertexBase = InRenderingData.VertexOffsetPosition;
		const size_t VertexCount = InMeshData.VertexData.size();
		for (const FRenderingDataSection& Section : InRenderingData.Sections)
		{
			const size_t FirstIndex = Section.IndexOffsetPosition;
			if (FirstIndex >= InMeshData.IndexData.size() ||
				Section.IndexSize > InMeshData.IndexData.size() - FirstIndex)
			{
				continue;
			}

			const size_t IndexEnd = FirstIndex + Section.IndexSize;
			for (size_t Index = FirstIndex; Index + 2 < IndexEnd; Index += 3)
			{
				// guoyu:合并缓冲区的索引仍相对网格起点，拾取要使用与绘制相同的顶点偏移。
				const size_t Index0 = VertexBase + InMeshData.IndexData[Index];
				const size_t Index1 = VertexBase + InMeshData.IndexData[Index + 1];
				const size_t Index2 = VertexBase + InMeshData.IndexData[Index + 2];
				if (Index0 >= VertexCount || Index1 >= VertexCount || Index2 >= VertexCount)
				{
					continue;
				}

				const XMVECTOR Vertex0 = XMLoadFloat3(&InMeshData.VertexData[Index0].Position);
				const XMVECTOR Vertex1 = XMLoadFloat3(&InMeshData.VertexData[Index1].Position);
				const XMVECTOR Vertex2 = XMLoadFloat3(&InMeshData.VertexData[Index2].Position);
				float TriangleDistance;
				if (TriangleTests::Intersects(LocalOrigin, LocalDirection, Vertex0, Vertex1, Vertex2, TriangleDistance) &&
					TriangleDistance < ClosestLocalDistance)
				{
					ClosestLocalDistance = TriangleDistance;
				}
			}
		}
	}
}

bool FCollisionSceneQuery::IsIgnoreComponents(CComponent* InComponent, const std::vector<CComponent*>& IgnoreComponents)
{
	for (auto& Tmp : IgnoreComponents)
	{
		if (Tmp == InComponent)
		{
			return true;
		}
	}

	return false;
}

bool FCollisionSceneQuery::RaycastSingle(
	CWorld*,
	const XMVECTOR& OriginPoint,
	const XMVECTOR& Direction,
	const XMMATRIX& ViewInverseMatrix,
	FCollisionResult& OutResult)
{
	OutResult = FCollisionResult();
	const XMVECTOR WorldOrigin = XMVector3TransformCoord(OriginPoint, ViewInverseMatrix);
	const XMVECTOR WorldDirection = XMVector3Normalize(XMVector3TransformNormal(Direction, ViewInverseMatrix));
	float ClosestWorldDistance = FLT_MAX;
	for (const std::shared_ptr<FRenderingData>& RenderingData : FGeometry::RenderingDatas)
	{
		CMeshComponent* Mesh = RenderingData ? RenderingData->Mesh : nullptr;
		if (!Mesh || !Mesh->IsVisible() || !Mesh->IsPickup())
		{
			continue;
		}

		const EMeshRenderLayerType RenderLayer = Mesh->GetRenderLayerType();
		if (RenderLayer == RENDERLAYER_BACKGROUND || RenderLayer == RENDERLAYER_OPERATION_HANDLE ||
			RenderLayer == RENDERLAYER_OPERATION_HANDLE_ROT_PLANE)
		{
			continue;
		}

		GActorObject* Actor = dynamic_cast<GActorObject*>(Mesh->GetOuter());
		if (!Actor)
		{
			continue;
		}

		XMVECTOR LocalOrigin;
		XMVECTOR LocalDirection;
		const float LocalUnitsPerWorldUnit =
			TransformRayToMesh(*RenderingData, WorldOrigin, WorldDirection, LocalOrigin, LocalDirection);
		if (LocalUnitsPerWorldUnit == 0.f)
		{
			continue;
		}

		// guoyu:先把已有命中的世界距离换算到当前网格空间，再用包围盒排除更远网格。
		const float MaxLocalDistance = ClosestWorldDistance * LocalUnitsPerWorldUnit;
		float BoundDistance;
		if (!RenderingData->Bounds.Intersects(LocalOrigin, LocalDirection, BoundDistance) ||
			BoundDistance >= MaxLocalDistance)
		{
			continue;
		}

		float ClosestLocalDistance = MaxLocalDistance;
		if (const FVertexMeshData* MeshData = RenderingData->GetMeshRenderingData())
		{
			FindClosestTriangle(*RenderingData, *MeshData, LocalOrigin, LocalDirection, ClosestLocalDistance);
		}
		else if (const FSkinnedVertexMeshData* SkinnedMeshData = RenderingData->GetSkinnedMeshRenderingData())
		{
			FindClosestTriangle(*RenderingData, *SkinnedMeshData, LocalOrigin, LocalDirection, ClosestLocalDistance);
		}

		if (ClosestLocalDistance < MaxLocalDistance)
		{
			ClosestWorldDistance = ClosestLocalDistance / LocalUnitsPerWorldUnit;
			OutResult.bHit = true;
			OutResult.Component = Mesh;
			OutResult.Time = ClosestWorldDistance;
			OutResult.Distance = ClosestWorldDistance;
			OutResult.Actor = Actor;
			OutResult.RenderingData = RenderingData;
		}
	}

	return OutResult.bHit;
}

bool FCollisionSceneQuery::RaycastSingle(
	CWorld* InWorld, 
	GActorObject* InSpecificObjects, 
	const std::vector<CComponent*>& IgnoreComponents,
	const XMVECTOR& OriginPoint,
	const XMVECTOR& Direction,
	const XMMATRIX& ViewInverseMatrix,
	FCollisionResult& OutResult)
{
	const XMVECTOR WorldOrigin = XMVector3TransformCoord(OriginPoint, ViewInverseMatrix);
	const XMVECTOR WorldDirection = XMVector3TransformNormal(Direction, ViewInverseMatrix);
	for (size_t i = 0; i < FGeometry::RenderingDatas.size(); i++)
	{
		std::shared_ptr<FRenderingData>& InRenderingData = FGeometry::RenderingDatas[i];

		if (InRenderingData->Mesh->IsPickup())
		{
			if (!IsIgnoreComponents(InRenderingData->Mesh,IgnoreComponents))
			{		
				XMVECTOR LocalOriginPoint;
				XMVECTOR LocalDirection;

				if (TransformRayToMesh(
					*InRenderingData, WorldOrigin, WorldDirection, LocalOriginPoint, LocalDirection) == 0.f)
				{
					continue;
				}

				float BoundTime = 0.f;
				if (InRenderingData->Bounds.Intersects(LocalOriginPoint, LocalDirection, BoundTime))
				{
					if (GActorObject* InActorObject = dynamic_cast<GActorObject*>(InRenderingData->Mesh->GetOuter()))
					{
						if (InActorObject == InSpecificObjects)
						{
							OutResult.bHit = true;
							OutResult.Component = InRenderingData->Mesh;
							OutResult.Time = BoundTime;
							OutResult.Actor = InActorObject;

							//拿到渲染数据
							OutResult.RenderingData = InRenderingData;
						}
					}
				}
			}
		}
	}

	return OutResult.bHit;
}
