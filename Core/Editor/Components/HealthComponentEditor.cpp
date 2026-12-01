#include "HealthComponentEditor.h"
#include "../../ECS/HealthComponent.h"
#include "../../ECS/Registry.h"

#ifdef _DEBUG
#include <imgui.h>
#endif

bool HealthComponentEditor::Render(Entity& entity)
{
#ifdef _DEBUG

	HealthComponent* health = entity.Get<HealthComponent>();

	if (health == nullptr)
	{
		return false;
	}

	bool changed = false;

	ImGui::SeparatorText("Health");
	ImGui::PushID("HealthComponent");

	changed |= ImGui::DragFloat("Max Health", &health->maxHealth, 1.0f, 1, 10000);
	changed |= ImGui::DragFloat("Current Health", &health->health, 1.0f, 0, 10000);

	ImGui::PopID();

	return changed;

#else
	(void)entity;
	return false;
#endif
}
