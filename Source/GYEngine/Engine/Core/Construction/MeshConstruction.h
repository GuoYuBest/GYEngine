#pragma once
#include "../../Mesh/Core/MeshManage.h"
#include <type_traits>

namespace MeshConstruction
{
	template<class T,class MeshType,typename ...ParamTypes>
	T* CreateMeshComponent(CMeshManage* InManage,T *InMesh, ParamTypes &&...Params)
	{
		if (InManage && InMesh)
		{
            size_t HashKey = 0;
            InMesh->BuildKey(HashKey, forward<ParamTypes>(Params)...);

            if constexpr (std::is_same_v<MeshType, FSkinnedVertex>)
            {
                // guoyu:每个蒙皮组件持有自己的播放状态，建好动画数据后才登记几何体。
                FRenderContent<MeshType> MeshData;
                if (!InMesh->CreateMesh(MeshData, forward<ParamTypes>(Params)...) || !MeshData.Data.IsVaild())
                {
                    return nullptr;
                }
                InManage->GetRenderingPipeline()->BuildMesh(HashKey, InMesh, MeshData);
                InMesh->Initialize();
                return InMesh;
            }

            std::shared_ptr<FRenderingData> RenderingData;
            if (InManage->GetRenderingPipeline()->FindMeshRenderingDataByHash(HashKey, RenderingData, (int)InMesh->GetRenderLayerType()))
            {
                //生成一个默认的材质
                InMesh->SpawnDefaultMaterial();
                InManage->GetRenderingPipeline()->DuplicateMesh(InMesh, RenderingData);
            }
            else
            {
                //提取模型资源
                FRenderContent<MeshType> MeshData;
                InMesh->CreateMesh(MeshData, forward<ParamTypes>(Params)...);

                if (MeshData.Data.IsVaild())
                {
                    //构建mesh
                    InManage->GetRenderingPipeline()->BuildMesh(HashKey, InMesh, MeshData);
                }
                else
                {
                    InMesh->Destroy();
                    return NULL;
                }
            }

            InMesh->Initialize();

            return InMesh;
		}

        return NULL;
	}

    template<class T, typename ...ParamTypes>
    T* CreateMeshComponent(const FCreateObjectParam& InObjectParam,CMeshManage* InManage, ParamTypes &&...Params)
    {
        if (InManage)
        {
            T* InMesh = CreateObject<T>(InObjectParam,new T());//NewObject

            return CreateMeshComponent<T,FVertex>(InManage, InMesh, Params...);
        }

        return NULL;
    }

    template<class T, typename ...ParamTypes>
    T* CreateSkinnedMeshComponent(const FCreateObjectParam& InObjectParam, CMeshManage* InManage, ParamTypes &&...Params)
    {
        if (InManage)
        {
            T* InMesh = CreateObject<T>(InObjectParam, new T());//NewObject

            return CreateMeshComponent<T,FSkinnedVertex>(InManage, InMesh, Params...);
        }

        return NULL;
    }

}
