#pragma once
#include "../ECS/Entity.h"
#include <string>

struct InteractionEvent
{
	Entity player;
	Entity target;
};

struct TriggerEnterEvent
{
	Entity triggerEntity;
	Entity otherEntity;
};

struct TriggerExitEvent
{
	Entity triggerEntity;
	Entity otherEntity;
};

struct DialogueEvent
{
	Entity player;
	Entity npc;
	std::string dialogueId;
	std::string startNodeId;
};

struct PickupEvent
{
	Entity player;
	Entity pickupEntity;
};