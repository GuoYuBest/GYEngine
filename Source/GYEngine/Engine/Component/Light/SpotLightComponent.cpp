#include "SpotLightComponent.h"
#include "../../Mesh/Core/MeshManage.h"
#include "../../Component/Mesh/Core/MeshComponent.h"
#include "../../Mesh/Core/Material/Material.h"
#include "../../Core/Construction/MacroConstruction.h"

CSpotLightComponent::CSpotLightComponent()
	:Super()
	, ConicalInnerCorner(30.f)
	, ConicalOuterCorner(60.f)
{
#if EDITOR_ENGINE
	//读取模型资源
	string MeshPath = FEnginePathHelper::GetEngineBuiltinContentPath()+"/SpotMesh.obj";

	BUILD_OBJECT_PARAMETERS_BY_COMPONENT(, this);

	FIEParam IEParam;
	IEParam.bOriginalCoordinate = false;
	SetLightMesh(GetMeshManage()->CreateMeshComponent(Param, MeshPath, IEParam));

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
	LightType = ELightType::SpotLight;
}

void CSpotLightComponent::SetConicalInnerCorner(float InConicalInnerCorner)
{
	if (ConicalOuterCorner < InConicalInnerCorner)
	{
		ConicalOuterCorner = InConicalInnerCorner;
		ConicalInnerCorner = InConicalInnerCorner;
	}
	else
	{
		ConicalInnerCorner = InConicalInnerCorner;
	}
}

void CSpotLightComponent::SetConicalOuterCorner(float InConicalOuterCorner)
{
	if (ConicalInnerCorner > InConicalOuterCorner)
	{
		ConicalOuterCorner = InConicalOuterCorner;
		ConicalInnerCorner = InConicalOuterCorner;
	}
	else
	{
		ConicalOuterCorner = InConicalOuterCorner;
	}
}
