#pragma once
#include <optional>
#include "EventBus.h"
#include "../ECS/Registry.h"
#include "../ECS/TransformComponent.h"

class DialogueManager;
class DialogueRuntimeState;

class InteractionEventHandler 
{
public:
	static void SetupInteractionHandlers(EventBus& eventBus, DialogueManager& dialogueManager, DialogueRuntimeState& dialogueState);

	static std::optional<Entity> FindClosestInteractable(Entity player, Registry& registry);

private:
	static float CalculateDistance(const TransformComponent& a, const TransformComponent& b);
};