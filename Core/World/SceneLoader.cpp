#include "../ECS/CameraComponent.h"
#include "../ECS/ColliderComponent.h"
#include "../ECS/ControllerComponent.h"
#include "../ECS/DialogueComponent.h"
#include "../ECS/HealthComponent.h"
#include "../ECS/InteractableComponent.h"
#include "../ECS/MovementComponent.h"
#include "../ECS/PickupComponent.h"
#include "../ECS/Registry.h"
#include "../ECS/SpriteAnimationComponent.h"
#include "../ECS/SpriteComponent.h"
#include "../ECS/TagComponent.h"
#include "../ECS/TransformComponent.h"
#include "../Engine.h"
#include "../Events/Event.h"
#include "../Utility/AssetFilePaths.h"
#include "Scene.h"
#include "SceneLoader.h"
#include "TileMap.h"
#include <SDL2/SDL.h>
#include <algorithm>
#include <fstream>
#include <unordered_map>
#include <format>

namespace
{
	SDL_Scancode StringToScanCode(const std::string& name)
	{
		SDL_Keycode keycode = SDL_GetKeyFromName(name.c_str());

		if (keycode == SDLK_UNKNOWN)
		{
			SDL_Log("Unknown key name '%s', defaulting to SDLK_UNKNOWN", name.c_str());
			return SDL_SCANCODE_UNKNOWN;
		}

		return SDL_GetScancodeFromKey(keycode);
	}
}

std::expected<void, std::string> SceneLoader::LoadScene(const std::filesystem::path& sceneFilePath, Engine& engine, Scene& scene)
{
	const std::filesystem::path scenePath = AssetPaths::ResolveProjectAsset(sceneFilePath);

	std::ifstream file(scenePath);
	if (!file.is_open())
	{
		SDL_Log("Failed to open scene file: %s", scenePath.string().c_str());
		return std::unexpected("Failed to open scene file: " + scenePath.string());
	}

	Json document = Json::parse(file, nullptr, false);
	if (document.is_discarded())
	{
		SDL_Log("Failed to parse scene JSON file: %s", scenePath.string().c_str());
		return std::unexpected("Failed to parse scene JSON file: " + scenePath.string());
	}

	Json& animDef = document["animationSets"];
	if (!animDef.is_object())
	{
		SDL_Log("Scene file 'animationSets' must be an object.");
		return std::unexpected("Scene file 'animationSets' must be an object.");
	}

	std::string animSetPath = animDef.value("path", "");

	if (!engine.GetAnimationManager().LoadAnimationSet(animSetPath))
	{
		SDL_Log("Failed to load animation set from '%s'.", animSetPath.c_str());
		return std::unexpected("Failed to load animation set from '" + animSetPath + "'.");
	}

	scene.SetAnimationSetFilePath(animSetPath);

	if (!LoadTextureDefinitions(document, engine, scene) ||
		!LoadSoundDefinitions(document, engine, scene) ||
		!LoadMusicDefinitions(document, engine, scene) ||
		!LoadTileMapDefinitions(document, engine, scene) ||
		!LoadEntities(document, scene))
	{
		SDL_Log("Failed to load scene from file: %s", scenePath.string().c_str());
		return std::unexpected("Failed to load scene from file: " + scenePath.string());
	}

	return std::expected<void, std::string>();
}

std::expected<void, std::string> SceneLoader::SaveScene(const std::filesystem::path& sceneFilePath, Scene& scene)
{
	if (scene.GetAnimationSetFilePath().empty())
	{
		return std::unexpected("Cannot save scene: animation set path is empty.");
	}

	if (scene.GetTileMapFilePath().empty())
	{
		return std::unexpected("Cannot save scene: tile map path is empty.");
	}

	const auto textures = SerializeAssetDefinitions(scene.GetTextures(), scene.GetTextureFilePaths(), "texture");

	if (!textures)
	{
		return std::unexpected(textures.error());
	}

	const auto sounds = SerializeAssetDefinitions(scene.GetSounds(), scene.GetSoundFilePaths(), "sound");

	if (!sounds)
	{
		return std::unexpected(sounds.error());
	}

	const auto music = SerializeAssetDefinitions(scene.GetMusic(), scene.GetMusicFilePaths(), "music");

	if (!music)
	{
		return std::unexpected(music.error());
	}

	Json document =
	{
		{
			"textures",
			textures.value()
		},
		{
			"sounds",
			sounds.value()
		},
		{
			"music",
			music.value()
		},
		{
			"tileMap",
			{
				{
					"filePath",
					ToAssetPathString(scene.GetTileMapFilePath())
				}
			}
		},
		{
			"animationSets",
			{
				{
					"path",
					ToAssetPathString(scene.GetAnimationSetFilePath())
				}
			}
		},
		{ "entities", Json::array() }
	};

	std::vector<Entity> entities = scene.GetRegistry().GetAllEntities();

	std::sort(entities.begin(), entities.end(), 
		[](const Entity& left, const Entity& right)
		{
			return left.GetId() < right.GetId();
		});

	for (Entity entity : entities)
	{
		const auto entityDefinition = SerializeEntity(scene, entity);

		if (!entityDefinition)
		{
			return std::unexpected(entityDefinition.error());
		}

		document["entities"].push_back(entityDefinition.value());
	}

	const std::filesystem::path outputPath = AssetPaths::ResolveProjectAsset(sceneFilePath);

	std::error_code error;
	std::filesystem::create_directories(outputPath.parent_path(), error);

	if (error)
	{
		return std::unexpected(std::format("Failed to create scene directory: {}", error.message()));
	}

	std::ofstream file(outputPath);

	if (!file.is_open())
	{
		return std::unexpected(std::format("Failed to open scene file for writing: {}", outputPath.string()));
	}

	file << document.dump(2) << '\n';

	if (!file.good())
	{
		return std::unexpected(std::format("Failed to write scene file: {}", outputPath.string()));
	}

	return {};
}

#pragma region Private functions

bool SceneLoader::LoadEntities(const Json& document, Scene& scene)
{
	if (!document.contains("entities") || !document["entities"].is_array())
	{
		SDL_Log("Scene file is missing 'entities' array or it is not an array.");
		return false;
	}

	for (const auto& entityDef : document["entities"])
	{
		const std::string key = entityDef.value("key", "");

		Entity entity = scene.CreateEntity(key);

		if (!entity.IsValid())
		{
			SDL_Log("Failed to create entity with key '%s'.", key.c_str());

			return false;
		}

		ApplyTransformComponent(entityDef, entity);
		ApplyControllerComponent(entityDef, entity);
		ApplyMovementComponent(entityDef, entity);
		ApplySpriteComponent(entityDef, entity);
		ApplyAnimationComponent(entityDef, entity);
		ApplyTagComponent(entityDef, entity);
		ApplyColliderComponent(entityDef, entity);
		ApplyCameraComponent(entityDef, entity);
		ApplyInteractableComponent(entityDef, entity);
		ApplyDialogueComponent(entityDef, entity);
		ApplyPickupComponent(entityDef, entity);
	}

	return true;
}

bool SceneLoader::LoadTextureDefinitions(const Json& document, Engine& engine, Scene& scene)
{
	if (!document.contains("textures"))
	{
		return true;
	}

	if (!document["textures"].is_array())
	{
		SDL_Log("Scene file 'textures' must be an array.");
		return false;
	}

	for (const Json& textureDef : document["textures"])
	{
		if (!textureDef.contains("name") || !textureDef.contains("filePath"))
		{
			SDL_Log("Texture definition is missing 'name' or 'filePath'.");
			return false;
		}

		const std::string name = textureDef["name"].get<std::string>();
		const std::string filePath = textureDef["filePath"].get<std::string>();

		if (!engine.GetTextureManager().LoadTexture(name, filePath))
		{
			SDL_Log("Failed to load texture '%s' from '%s'.", name.c_str(), filePath.c_str());
			return false;
		}

		scene.AddTexture(name, filePath);
	}

	return true;
}

bool SceneLoader::LoadSoundDefinitions(const Json& document, Engine& engine, Scene& scene)
{
	if (!document.contains("sounds"))
	{
		return true;
	}

	if (!document["sounds"].is_array())
	{
		SDL_Log("Scene file 'sounds' must be an array.");
		return false;
	}

	for (const Json& soundDef : document["sounds"])
	{
		if (!soundDef.contains("name") || !soundDef.contains("filePath"))
		{
			SDL_Log("Sound definition is missing 'name' or 'filePath'.");
			return false;
		}

		const std::string name = soundDef["name"].get<std::string>();
		const std::string filePath = soundDef["filePath"].get<std::string>();

		if (!engine.GetSoundManager().LoadSound(name, filePath))
		{
			SDL_Log("Failed to load sound '%s' from '%s'.", name.c_str(), filePath.c_str());
			return false;
		}

		scene.AddSound(name, filePath);
	}

	return true;
}

bool SceneLoader::LoadTileMapDefinitions(const Json& document, Engine& engine, Scene& scene)
{
	if (!document.contains("tileMap"))
	{
		return false;
	}

	if (!document["tileMap"].is_object())
	{
		SDL_Log("Scene file 'tileMap' must be an object.");
		return false;
	}

	const Json& tileMapDef = document["tileMap"];

	if (!tileMapDef.contains("filePath") || !tileMapDef["filePath"].is_string())
	{
		SDL_Log("Tile map definition is missing 'filePath'.");
		return false;
	}

	const std::filesystem::path filePath = tileMapDef["filePath"].get<std::string>();

	std::optional<TileMap> loadedTileMap = engine.GetMapManager().ParseFromTMJ(filePath);

	if (!loadedTileMap.has_value())
	{
		SDL_Log("Failed to load tile map '%s'.", filePath.string().c_str());
		return false;
	}

	scene.GetTileMap() = std::move(loadedTileMap.value());
	scene.SetTileMapFilePath(filePath);

	return true;
}

bool SceneLoader::LoadMusicDefinitions(const Json& document, Engine& engine, Scene& scene)
{
	if (!document.contains("music"))
	{
		return true;
	}

	if (!document["music"].is_array())
	{
		SDL_Log("Scene file 'music' must be an array.");
		return false;
	}

	for (const Json& musicDef : document["music"])
	{
		if (!musicDef.contains("name") || !musicDef.contains("filePath"))
		{
			SDL_Log("Music definition is missing 'name' or 'filePath'.");
			return false;
		}

		const std::string name = musicDef["name"].get<std::string>();
		const std::string filePath = musicDef["filePath"].get<std::string>();

		if (!engine.GetSoundManager().LoadMusic(name, filePath))
		{
			SDL_Log("Failed to load music '%s' from '%s'.", name.c_str(), filePath.c_str());
			return false;
		}

		scene.AddMusic(name, filePath);
	}

	return true;
}

bool SceneLoader::LoadAnimationSetDefinitions(const Json& animDef, Engine& engine)
{
	if (!animDef.contains("animationSets"))
	{
		return true; // Optional section
	}

	if (!animDef["animationSets"].is_array())
	{
		SDL_Log("Scene file 'animationSets' must be an array.");
		return false;
	}

	for (const Json& animSetDef : animDef["animationSets"])
	{
		if (!animSetDef.contains("name") || !animSetDef.contains("filePath"))
		{
			SDL_Log("AnimationSet definition is missing 'name' or 'filePath'.");
			return false;
		}

		const std::string name = animSetDef["name"].get<std::string>();
		const std::string filePath = animSetDef["filePath"].get<std::string>();

		if (!engine.GetAnimationManager().LoadAnimationSet(filePath))
		{
			SDL_Log("Failed to load animation set from '%s'.", filePath.c_str());
			return false;
		}
	}

	return true;
}

void SceneLoader::ApplyControllerComponent(const Json& entityDef, Entity& entity)
{
	if (!entityDef.contains("controller") || !entityDef["controller"].is_object())
	{
		return;
	}

	const Json& controllerDef = entityDef["controller"];

	if (!controllerDef.contains("path"))
	{
		return;
	}

	const std::string path = controllerDef["path"].get<std::string>();

	const std::filesystem::path resolvedPath = AssetPaths::ResolveAsset(path);

	std::ifstream file(resolvedPath);

	if (!file.is_open())
	{
		SDL_Log("Failed to open controller path file: %s", resolvedPath.string().c_str());
		return;
	}

	Json controllerJson = Json::parse(file, nullptr, false);

	if (controllerJson.is_discarded())
	{
		SDL_Log("Failed to parse controller JSON file: %s", resolvedPath.string().c_str());
		return;
	}

	if (!controllerJson.contains("actions") || !controllerJson["actions"].is_array())
	{
		SDL_Log("Controller JSON is missing 'actions' array or it is not an array.");
		return;
	}

	auto& controller = entity.Add<ControllerComponent>();
	controller.m_sourcePath = path;

	// Loop through actions array
	for (const auto& action : controllerJson["actions"])
	{
		if (!action.contains("action") || !action["action"].is_string())
		{
			continue;
		}

		std::string actionName = action["action"].get<std::string>();

		std::transform(actionName.begin(), actionName.end(), actionName.begin(),
			[](unsigned char c) { return std::tolower(c); });

		if (actionName == "left")
		{
			controller.moveLeftPrimary = StringToScanCode(action.value("primary", ""));
			controller.moveLeftSecondary = StringToScanCode(action.value("secondary", ""));
		}
		else if (actionName == "right")
		{
			controller.moveRightPrimary = StringToScanCode(action.value("primary", ""));
			controller.moveRightSecondary = StringToScanCode(action.value("secondary", ""));
		}
		else if (actionName == "up")
		{
			controller.moveUpPrimary = StringToScanCode(action.value("primary", ""));
			controller.moveUpSecondary = StringToScanCode(action.value("secondary", ""));
		}
		else if (actionName == "down")
		{
			controller.moveDownPrimary = StringToScanCode(action.value("primary", ""));
			controller.moveDownSecondary = StringToScanCode(action.value("secondary", ""));
		}
		else if (actionName == "interact")
		{
			controller.interactPrimary = StringToScanCode(action.value("primary", ""));
			controller.interactSecondary = StringToScanCode(action.value("secondary", ""));
		}
	}
}

void SceneLoader::ApplyInteractableComponent(const Json& entityDef, Entity& entity)
{
	if (!entityDef.contains("interactable") || !entityDef["interactable"].is_object())
	{
		return;
	}

	const Json& interactableDef = entityDef["interactable"];

	entity.Add<InteractableComponent>(
		interactableDef.value("interactionRange", 200.0f),
		interactableDef.value("requiresKey", true),
		interactableDef.value("oneShot", false),
		interactableDef.value("used", false)
	);
}

void SceneLoader::ApplyMovementComponent(const Json& entityDef, Entity& entity)
{
	if (!entityDef.contains("movement") || !entityDef["movement"].is_object())
	{
		return;
	}

	const Json& movementDef = entityDef["movement"];
	auto& movement = entity.Add<MovementComponent>();

	if (!movementDef.contains("moveSpeed"))
	{
		SDL_Log("Movement component doesn't contain 'moveSpeed' property");
		return;
	}

	movement.moveSpeed = movementDef.value("moveSpeed", movement.moveSpeed);
}

void SceneLoader::ApplyCameraComponent(const Json& entityDef, Entity& entity)
{
	if (!entityDef.contains("camera") || !entityDef["camera"].is_object())
	{
		return;
	}

	const Json& cameraDef = entityDef["camera"];

	auto& camera = entity.Add<CameraComponent>();

	camera.m_mode = cameraDef.value("mode", CameraMode::Follow);
	camera.m_zoom = cameraDef.value("zoom", 1.0f);
	camera.m_isActive = cameraDef.value("active", true);
	camera.m_shouldFollow = cameraDef.value("shouldFollow", true);
	camera.m_viewport.x = cameraDef.value("x", 0);

	const Json& viewport = cameraDef.value(
		"viewport",
		Json{ { "x", 0 }, { "y", 0 }, { "width", 800 }, { "height", 600 } });

	camera.m_viewport = {
		viewport.value("x", 0),
		viewport.value("y", 0),
		viewport.value("width", 800),
		viewport.value("height", 600)
	};

	const Json& offset = cameraDef.value(
		"followOffset",
		Json{ { "x", 0.0f }, { "y", 0.0f } });

	camera.m_followOffset = {
		offset.value("x", 0.0f),
		offset.value("y", 0.0f)
	};
}

void SceneLoader::ApplyColliderComponent(const Json& entityDef, Entity& entity)
{
	if (!entityDef.contains("collider") || !entityDef["collider"].is_object())
	{
		return;
	}

	const Json& colliderDef = entityDef["collider"];
	const int width = colliderDef.value("width", 0);
	const int height = colliderDef.value("height", 0);

	if (width <= 0 || height <= 0)
	{
		SDL_Log("Collider definition has invalid width or height.");
		return;
	}

	auto& collider = entity.Add<ColliderComponent>(
		width,
		height,
		colliderDef.value("offsetX", 0),
		colliderDef.value("offsetY", 0),
		colliderDef.value("isStatic", false));

	collider.m_isTrigger = colliderDef.value("isTrigger", false);
}

void SceneLoader::ApplyTagComponent(const Json& entityDef, Entity& entity)
{
	if (!entityDef.contains("tag") || !entityDef["tag"].is_string())
	{
		return;
	}

	entity.Add<TagComponent>(entityDef["tag"].get<std::string>());
}

void SceneLoader::ApplyAnimationComponent(const Json& entityDef, Entity& entity)
{
	if (!entityDef.contains("animation") || !entityDef["animation"].is_object())
	{
		return;
	}

	const Json& animDef = entityDef["animation"];

	if (!animDef.contains("setName"))
	{
		SDL_Log("Animation component missing 'setName'.");
		return;
	}

	auto& animation = entity.Add<SpriteAnimationComponent>();

	animation.animationSetName = animDef["setName"].get<std::string>();
	animation.currentAnimation = animDef.value("currentAnimation", AnimationState::Idle);
	animation.speedMultiplier = animDef.value("speedMultiplier", 1.0f);
	animation.isPlaying = animDef.value("isPlaying", true);
}

void SceneLoader::ApplySpriteComponent(const Json& entityDef, Entity& entity)
{
	if (!entityDef.contains("sprite") || !entityDef["sprite"].is_object())
	{
		return;
	}

	const Json& spriteDef = entityDef["sprite"];

	if (!spriteDef.contains("texture") || !spriteDef["texture"].is_string())
	{
		SDL_Log("Sprite definition is missing 'texture'.");
		return;
	}

	const std::string textureName = spriteDef["texture"].get<std::string>();
	const int width = spriteDef.value("width", 0);
	const int height = spriteDef.value("height", 0);

	if (width <= 0 || height <= 0)
	{
		SDL_Log("Sprite definition has invalid width or height.");
		return;
	}

	SpriteComponent* sprite = nullptr;

	if (spriteDef.contains("sourceRect") && spriteDef["sourceRect"].is_object())
	{
		const Json& sourceRectDef = spriteDef["sourceRect"];

		SDL_Rect sourceRect
		{
			.x = sourceRectDef.value("x", 0),
			.y = sourceRectDef.value("y", 0),
			.w = sourceRectDef.value("w", 0),
			.h = sourceRectDef.value("h", 0)
		};

		sprite = &entity.Add<SpriteComponent>(textureName, sourceRect, width, height);
	}
	else
	{
		sprite = &entity.Add<SpriteComponent>(textureName, width, height);
	}

	sprite->m_isVisible = spriteDef.value("isVisible", sprite->m_isVisible);
}

void SceneLoader::ApplyTransformComponent(const Json& entityDef, Entity& entity)
{
	if (!entityDef.contains("transform") || !entityDef["transform"].is_object())
	{
		return;
	}

	const Json& transformDef = entityDef["transform"];

	entity.Add<TransformComponent>(
		transformDef.value("x", 0.0f),
		transformDef.value("y", 0.0f),
		transformDef.value("rotation", 0.0f),
		transformDef.value("scaleX", 1.0f),
		transformDef.value("scaleY", 1.0f)
	);
}

void SceneLoader::ApplyDialogueComponent(const Json& entityDef, Entity& entity)
{
	if (!entityDef.contains("dialogue") || !entityDef["dialogue"].is_object())
	{
		return;
	}

	const Json& dialogueDef = entityDef["dialogue"];

	entity.Add<DialogueComponent>(
		dialogueDef.value("dialogueId", ""),
		dialogueDef.value("startNodeId", "start"),
		dialogueDef.value("repeatNodeId", "")
	);
}

void SceneLoader::ApplyPickupComponent(const Json& entityDef, Entity& entity)
{
	if (!entityDef.contains("pickup") || !entityDef["pickup"].is_object())
	{
		return;
	}

	entity.Add<PickupComponent>();
}

void SceneLoader::ApplyHealthComponent(const Json& entityDef, Entity& entity)
{
	if (!entityDef.contains("health") || !entityDef["health"].is_object())
	{
		return;
	}

	const Json& healthDef = entityDef["health"];
	
	entity.Add<HealthComponent>(
		healthDef.value("health", 100.0f),
		healthDef.value("maxHealth", 100.0f)
	);
}

std::string SceneLoader::ToAssetPathString(const std::filesystem::path& filePath)
{
	return filePath.generic_string();
}

std::expected<Json, std::string> SceneLoader::SerializeAssetDefinitions(const std::vector<std::string>& assetNames, const AssetFilePaths& filePaths, 
																		std::string_view assetType) 
{
	Json definitions = Json::array();

	for (const std::string& name : assetNames)
	{
		const auto pathIt = filePaths.find(name);

		if (pathIt == filePaths.end() || pathIt->second.empty())
		{			
			return std::unexpected(std::format("Missing file path for {} asset '{}'.", assetType, name));
		}

		definitions.push_back(
			{
				{ "name", name },
				{ "filePath", ToAssetPathString(pathIt->second) }
			});
	}

	return definitions;
}

std::expected<Json, std::string> SceneLoader::SerializeEntity(Scene& scene, const Entity& entity)
{
	Json entityDefinition = Json::object();

	const std::string_view key = scene.GetEntityKey(entity);

	if (!key.empty())
	{
		entityDefinition["key"] = key;
	}

	if (const TransformComponent* transform = entity.Get<TransformComponent>())
	{
		entityDefinition["transform"] =
		{
			{ "x", transform->x },
			{ "y", transform->y },
			{ "rotation", transform->rotation },
			{ "scaleX", transform->scaleX },
			{ "scaleY", transform->scaleY }
		};
	}

	if (const TagComponent* tag = entity.Get<TagComponent>())
	{
		entityDefinition["tag"] = tag->Tag;
	}

	if (const MovementComponent* movement = entity.Get<MovementComponent>())
	{
		entityDefinition["movement"] =
		{
			{ "moveSpeed", movement->moveSpeed }
		};
	}

	if (const SpriteComponent* sprite = entity.Get<SpriteComponent>())
	{
		Json spriteDefinition =
		{
			{ "texture", sprite->m_textureName },
			{ "width", sprite->m_width },
			{ "height", sprite->m_height },
			{ "isVisible", sprite->m_isVisible }
		};

		if (sprite->m_hasSourceRect)
		{
			spriteDefinition["sourceRect"] =
			{
				{ "x", sprite->m_sourceRect.x },
				{ "y", sprite->m_sourceRect.y },
				{ "w", sprite->m_sourceRect.w },
				{ "h", sprite->m_sourceRect.h }
			};
		}

		entityDefinition["sprite"] = std::move(spriteDefinition);
	}

	if (const ColliderComponent* collider = entity.Get<ColliderComponent>())
	{
		entityDefinition["collider"] =
		{
			{ "width", collider->m_width },
			{ "height", collider->m_height },
			{ "offsetX", collider->m_offsetX },
			{ "offsetY", collider->m_offsetY },
			{ "isStatic", collider->m_isStatic },
			{ "isTrigger", collider->m_isTrigger }
		};
	}

	if (const CameraComponent* camera = entity.Get<CameraComponent>())
	{
		entityDefinition["camera"] =
		{
			{ "mode", camera->m_mode },
			{ "zoom", camera->m_zoom },
			{ "active", camera->m_isActive },
			{ "shouldFollow", camera->m_shouldFollow },
			{
				"viewport",
				{
					{ "x", camera->m_viewport.x },
					{ "y", camera->m_viewport.y },
					{ "width", camera->m_viewport.w },
					{ "height", camera->m_viewport.h }
				}
			},
			{
				"followOffset",
				{
					{ "x", camera->m_followOffset.x },
					{ "y", camera->m_followOffset.y }
				}
			}
		};
	}

	if (const SpriteAnimationComponent* animation = entity.Get<SpriteAnimationComponent>())
	{
		entityDefinition["animation"] =
		{
			{ "setName", animation->animationSetName },
			{ "currentAnimation", animation->currentAnimation },
			{ "speedMultiplier", animation->speedMultiplier },
			{ "isPlaying", animation->isPlaying }
		};
	}

	if (const InteractableComponent* interactable = entity.Get<InteractableComponent>())
	{
		entityDefinition["interactable"] =
		{
			{ "interactionRange", interactable->interactionDistance },
			{ "requiresKey", interactable->requiresKey },
			{ "oneShot", interactable->oneShot },
			{ "used", interactable->used }
		};
	}


	if (const DialogueComponent* dialogue = entity.Get<DialogueComponent>())
	{
		entityDefinition["dialogue"] =
		{
			{ "dialogueId", dialogue->dialogueId },
			{ "startNodeId", dialogue->startNodeId },
			{ "repeatNodeId", dialogue->repeatNodeId }
		};
	}

	if (const ControllerComponent* controller = entity.Get<ControllerComponent>())
	{
		if (controller->m_sourcePath.empty())
		{
			return std::unexpected(
				"Entity " +
				std::to_string(entity.GetId()) +
				" has a controller with no source path.");
		}

		entityDefinition["controller"] =
		{
			{
				"path",
				ToAssetPathString(controller->m_sourcePath)
			}
		};
	}

	if (entity.HasComponent<PickupComponent>())
	{
		entityDefinition["pickup"] = Json::object();
	}

	if (const HealthComponent* health = entity.Get<HealthComponent>())
	{
		entityDefinition["health"] =
		{
			{ "health", health->health },
			{ "maxHealth", health->maxHealth }
		};
	}

	return entityDefinition;
}

#pragma endregion