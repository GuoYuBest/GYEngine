#include "DetailsEditor.h"
#include "Mappings/BoolDetailsMapping.h"
#include "Mappings/IntDetailsMapping.h"
#include "Mappings/FloatDetailsMapping.h"
#include "Mappings/StringDetailsMapping.h"
#include "Mappings/MapDetailsMapping.h"
#include "Mappings/ArrayDetailsMapping.h"
#include "Mappings/Vector3DDetailsMapping.h"
#include "Mappings/ActorObjectDetailsMapping.h"
#include "Mappings/RotatorDetailsMapping.h"
#include "Mappings/XMFLOAT3DetailsMapping.h"
#include "Core/RegisterDetailsMapping.h"
#include "../../Engine/Actor/Core/ActorObject.h"

FDetailsEditor::FDetailsEditor()
{

}

void FDetailsEditor::InitializeEditor()
{
	//变量映射
	FRegisterDetailsMapping::RegisterPropertyDetails("bool", FBoolDetailsMapping::MakeDetailsMapping());
	FRegisterDetailsMapping::RegisterPropertyDetails("int", FIntDetailsMapping::MakeDetailsMapping());
	FRegisterDetailsMapping::RegisterPropertyDetails("float", FFloatDetailsMapping::MakeDetailsMapping());
	FRegisterDetailsMapping::RegisterPropertyDetails("string", FStringDetailsMapping::MakeDetailsMapping());
	FRegisterDetailsMapping::RegisterPropertyDetails("map", FMapDetailsMapping::MakeDetailsMapping());
	FRegisterDetailsMapping::RegisterPropertyDetails("vector", FArrayDetailsMapping::MakeDetailsMapping());
	FRegisterDetailsMapping::RegisterPropertyDetails("fvector_3d", FVector3DDetailsMapping::MakeDetailsMapping());
	FRegisterDetailsMapping::RegisterPropertyDetails("XMFLOAT3", FXMFLOAT3DetailsMapping::MakeDetailsMapping());
	FRegisterDetailsMapping::RegisterPropertyDetails("frotator", FRotatorDetailsMapping::MakeDetailsMapping());

	//类的映射
	FRegisterDetailsMapping::RegisterClassDetails("GActorObject",FActorObjectDetailsMapping::MakeDetailsMapping());
}

void FDetailsEditor::DrawEditor(float DeltaTime)
{

}

void FDetailsEditor::ShutdownEditor()
{
}

void FDetailsEditor::UpdateActorDetailsEditor(GActorObject* InUpdateActor)
{
	if (!InUpdateActor)
	{
		return;
	}

	ImGui::PushID(InUpdateActor->GetGuidString().c_str());
	ImGui::TextUnformatted(InUpdateActor->GetName().c_str());
	if (ImGui::CollapsingHeader("Components", ImGuiTreeNodeFlags_DefaultOpen))
	{
		FRegisterDetailsMapping::UpdateClassWidget(InUpdateActor);
	}

	CPropertyObject* Properties = InUpdateActor->GetNativeClass().Property;
	if (FRegisterDetailsMapping::HasEditableProperties(Properties) &&
		ImGui::CollapsingHeader("Properties", ImGuiTreeNodeFlags_DefaultOpen))
	{
		FRegisterDetailsMapping::UpdatePropertyWidget(Properties);
	}
	ImGui::PopID();
}
