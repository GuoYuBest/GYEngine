#include "OutsideDetailsEditor.h"
#include "../../Common/OperationHandleSelectManage.h"
#include "../../Engine/Actor/Light/Core/Light.h"
#include "../../Engine/Component/Light/Core/LightComponent.h"

#include <cmath>

FOutsideDetailsEditor::FOutsideDetailsEditor(bool& InOpen)
	: bOpen(InOpen)
{
}

void FOutsideDetailsEditor::InitializeEditor()
{
	Super::InitializeEditor();
}

void FOutsideDetailsEditor::DrawEditor(float DeltaTime)
{
	if (bOpen)
	{
		ImGui::SetNextWindowSize(ImVec2(500, 400), ImGuiCond_FirstUseEver);

		if (ImGui::Begin("DetailsEditor", &bOpen) && bOpen)
		{
			auto* Actor = FOperationHandleSelectManage::Get()->GetSelectedActor();
			UpdateActorDetailsEditor(Actor);
			if (auto* Light = dynamic_cast<GLight*>(Actor); Light && Light->GetLightComponent())
			{
				const auto& Current = const_cast<CLightComponent*>(Light->GetLightComponent())->GetLightIntensity();
				float Intensity[] = { Current.x, Current.y, Current.z };
				ImGui::PushID(Light->GetGuidString().c_str());
				if (ImGui::InputFloat3("Light Intensity (RGB)", Intensity, "%.6g") &&
					std::isfinite(Intensity[0]) && std::isfinite(Intensity[1]) && std::isfinite(Intensity[2]))
				{
					Light->SetLightIntensity(fvector_3d(std::fmax(Intensity[0], 0.f),
						std::fmax(Intensity[1], 0.f), std::fmax(Intensity[2], 0.f)));
				}
				ImGui::PopID();
			}
		}
		ImGui::End();
	}
}

void FOutsideDetailsEditor::ShutdownEditor()
{
}
