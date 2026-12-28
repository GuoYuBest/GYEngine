#include "ParallelLightComponent.h"
#include "../../Mesh/Core/MeshManage.h"
#include "../../Component/Mesh/Core/MeshComponent.h"
#include "../../Mesh/Core/Material/Material.h"
#include "../../Core/Construction/MacroConstruction.h"

CParallelLightComponent::CParallelLightComponent()
	:Super()
{
#if EDITOR_ENGINE
	//读取模型资源
	string MeshPath = FEnginePathHelper::GetEngineBuiltinContentPath() + "/SunMesh.obj";

	BUILD_OBJECT_PARAMETERS_BY_COMPONENT(, this);

	FIEParam IEParam;
	IEParam.bOriginalCoordinate = false;
	SetLightMesh(GetMeshManage()->CreateMeshComponent(Param,MeshPath, IEParam));

	//设置太阳为线框模式
	if (GetLightMesh())
	{
		if (CMaterial *InMaterial = (*GetLightMesh()->GetMaterials())[0])
		{
			InMaterial->SetMaterialType(EMaterialType::BaseColor);
			InMaterial->SetMaterialDisplayStatus(EMaterialDisplayStatusType::WireframeDisplay);
			InMaterial->SetBaseColor(fvector_4d(1.0f,0.7f,1.0f,1.0f));
		}
	}

#endif
	LightType = ELightType::DirectionalLight;
}
