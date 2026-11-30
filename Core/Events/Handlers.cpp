#include "../ECS/DialogueComponent.h"
#include "../ECS/InteractableComponent.h"
#include "../ECS/PickupComponent.h"
#include "../Managers/DialogueManager.h"
#include "../Systems/DialogueSystem.h"
#include "../Utility/DialogueRuntimeState.h"
#include "Handlers.h"
#include <cmath>

void InteractionEventHandler::SetupInteractionHandlers(EventBus& eventBus, DialogueManager& dialogueManager, DialogueRuntimeState& dialogueState)
{
    eventBus.Subscribe<InteractionEvent>([&eventBus, &dialogueState](const InteractionEvent &event)
    {
		Entity target = event.target;
        auto* interactable = target.Get<InteractableComponent>();

        if (!interactable || (interactable->oneShot && interactable->used) || dialogueState.m_isActive)
        {
            return;
        }

        if (target.HasComponent<PickupComponent>())
        {
            eventBus.Emit(PickupEvent{ event.player, target });
            return;
        }

        const auto* dialogue = target.Get<DialogueComponent>();
        if (dialogue)
        {
            eventBus.Emit(DialogueEvent{ event.player, target, dialogue->dialogueId, dialogue->startNodeId });
        }
    });

    eventBus.Subscribe<DialogueEvent>(
        [&dialogueManager, &dialogueState](const DialogueEvent& event)
        {
            const Dialogue* dialogue = dialogueManager.FindDialogue(event.dialogueId);
            if (!dialogue)
            {
                return;
            }

            Entity target = event.npc;
            auto* dialogueComponent = target.Get<DialogueComponent>();

            if (dialogueComponent && !dialogueComponent->repeatNodeId.empty() &&
                !dialogue->m_nodes.contains(dialogueComponent->repeatNodeId))
            {
                return;
            }

            if (!DialogueSystem::Start(dialogueState, *dialogue, event.startNodeId))
            {
                return;
            }

            if (dialogueComponent && !dialogueComponent->repeatNodeId.empty())
            {
                dialogueComponent->startNodeId = dialogueComponent->repeatNodeId;
            }

            if (auto* interactable = target.Get<InteractableComponent>();
                interactable && interactable->oneShot)
            {
                interactable->used = true;
            }
        });
}

std::optional<Entity> InteractionEventHandler::FindClosestInteractable(Entity player, Registry& registry)
{
    const TransformComponent *playerTransform = player.Get<TransformComponent>();

    if (!playerTransform)
    {
        return std::nullopt;
    }

    std::optional<Entity> closestEntity = std::nullopt;
    float closestDistance = std::numeric_limits<float>::max();

	registry.ForEach<InteractableComponent, TransformComponent>(
		[&](Entity entity, const InteractableComponent& interactable, const TransformComponent& transform)
		{
			if (interactable.used && interactable.oneShot)
			{
				return; // Skip used interactables
			}

            float distance = CalculateDistance(*playerTransform, transform);
            if (distance < closestDistance && distance <= interactable.interactionDistance)
            {
                closestDistance = distance;
                closestEntity = entity;
            }
        });

    return closestEntity;
}

float InteractionEventHandler::CalculateDistance(const TransformComponent& a, const TransformComponent& b)
{
    float dx = b.x - a.x;
    float dy = b.y - a.y;

    return std::sqrt(dx * dx + dy * dy);
}