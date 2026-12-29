#include "ActorObjectDetailsMapping.h"
#include "../../../Engine/Actor/Core/ActorObject.h"
#include "../../../Engine/Component/Light/RectLightComponent.h"
#include "../../../Engine/Component/TransformationComponent.h"
#include "../Core/RegisterDetailsMapping.h"

void FActorObjectDetailsMapping::UpdateDetailsWidget(CCoreMinimalObject* InCoreMinimalObject)
{
	if (GActorObject* InActorObject = dynamic_cast<GActorObject*>(InCoreMinimalObject))
	{
		if (InActorObject->GetRootComponent())
		{
			DrawComponentTree(InActorObject->GetRootComponent(), 0);
		}
	}
}

void FActorObjectDetailsMapping::DrawComponentTree(CComponent* InComponent, int ID)
{
	ImGui::PushID(ID);

	const ImGuiTreeNodeFlags Flags = ID == 0 ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None;
	const bool bNodeOpen = ImGui::TreeNodeEx(
		InComponent->GetGuidString().c_str(),
		Flags,
		"%s",
		InComponent->GetName().c_str());

	if (bNodeOpen)
	{
		const char* HiddenCategory = dynamic_cast<CRectLightComponent*>(InComponent) ? "Lighting" : "";
		FRegisterDetailsMapping::UpdatePropertyWidget(InComponent->GetNativeClass().Property, HiddenCategory);

		for (auto* Child : InComponent->GetChildrens())
		{
			DrawComponentTree(Child, ++ID);
		}

		ImGui::TreePop();
	}

	ImGui::PopID();
}

shared_ptr<FClassDetailsMapping> FActorObjectDetailsMapping::MakeDetailsMapping()
{
	return make_shared<FActorObjectDetailsMapping>();
}
