#include "PickupComponentEditor.h"
#include "../../ECS/PickupComponent.h"
#include "../../ECS/Registry.h"

#ifdef _DEBUG
#include <imgui.h>
#endif 

bool PickupComponentEditor::Render(Entity& entity)
{
#ifdef _DEBUG

	PickupComponent* pickup = entity.Get<PickupComponent>();

	if (pickup == nullptr)
	{
		return false;
	}

	bool changed = false;

	ImGui::SeparatorText("Pickup");
	ImGui::PushID("PickupComponent");

	ImGui::PopID();

	return changed;

#else
	(void)entity;
	return false;
#endif
}