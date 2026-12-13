#include "ecs_world.hpp"
#include "components.hpp"

#include <cmath>
#include <algorithm>

// constructor + cached queries
GameWorld::GameWorld() :
    players_(world_.query_builder<Position, Orientation, const Player>().cached().build()),
    cameras_(world_.query_builder<const Position, const Orientation, const Player>().cached().build()),
    rotating_(world_.query_builder<Orientation, const Rotation>().cached().build()),
    renderables_(world_.query_builder<const Position, const Orientation, const Scale, const Mesh>().cached().build()),
    goals_(world_.query_builder<const Position>().with<Goal>().cached().build()),
    names_(world_.query_builder<const Name>().cached().build()) {}

void GameWorld::activate(const SceneData& scene)
{
    // remove old scene stuff
    // Destruction happens outside query iteration. Cached queries survive scene changes.
    for (auto entity : entities_)
    {
        // delete entity from its world & destroy its components
        entity.destruct();
    }

    // remove ids
    entities_.clear();
    // prepare capacity for at least that many ids
    entities_.reserve(scene.entities.size());

    for (const auto& data : scene.entities)
    {
        spawn(data);
    }
}

void GameWorld::resetPlayers(const SceneData& scene)
{
    // Reset each player to their scene spawn.
    players_.each([&](Position& position, Orientation& orientation, const Player& player)
    {
        for (const auto& spawn : scene.entities)
        {
            // Skip entities that aren't players.
            if (!spawn.player)
            {
                continue;
            }

            // Skip entities belonging to a different player.
            if (spawn.player->index != player.index)
            {
                continue;
            }

            position = spawn.position;
            orientation = spawn.orientation;

            break;
        }
    });
}

void GameWorld::update(const FrameCommands& commands, bool multiplayer, float dt, float animationFactor, PlayerLogicFunction logic)
{
    // Player movement system. Input is device-independent; P2 sleeps in solo mode.
    // Update each player using their input commands.
    players_.each([&](Position& position, Orientation& orientation, const Player& player)
    {
        // Do not update Player 2 in single-player mode.
        if (player.index == 1 && !multiplayer)
        {
            return;
        }

        const PlayerCommand& command = commands.player[player.index];

        if (logic)
        {
            PlayerLogicState state{position.x, position.y, position.z, orientation.yaw, orientation.pitch};

            const PlayerLogicInput input{command.forward, command.right, command.up, command.lookYaw,
                                         command.lookPitch, dt, command.sprint ? 1u : 0u};

            logic(&state, &input);

            position = {state.x, state.y, state.z};

            orientation.yaw = state.yaw;
            orientation.pitch = state.pitch;
        }
        else
        {
            updatePlayer(position, orientation, command, dt);
        }
    });

    // Rotation system. Runs ONCE per frame, never per viewport or shadow pass.
    // Update the rotation of all rotating entities.
    if (animationFactor != 0.0f)
    {
        rotating_.each([&](Orientation& orientation, const Rotation& rotation)
        {
            float rotationAmount = rotation.degreesPerSecond * dt * animationFactor;

            orientation.yaw += rotationAmount;
            orientation.yaw = std::fmod(orientation.yaw, 360.0f);
        });
    }
}

CameraPose GameWorld::camera(int index) const
{
    CameraPose pose{};
    bool found = false;
    // Find the requested player's camera.
    cameras_.each([&](const Position& position, const Orientation& orientation, const Player& player)
    {
        if (player.index != index)
        {
            return;
        }

        pose.position = position;
        pose.orientation = orientation;

        found = true;
    });

    if (!found)
    {
        throw std::logic_error("Missing ECS player");
    }

    return pose;
}

Position GameWorld::goalPosition() const
{
    Position position{};
    bool found = false;
    goals_.each([&](const Position& p)
    {
        position = p;
        found = true;
    });

    if (!found)
    {
        throw std::logic_error("Missing ECS goal");
    }

    return position;
}

flecs::entity_t GameWorld::spawn(const EntityData& data)
{
    // create new entity in the world
    // auto entity is an id
    auto entity = world_.entity();

    // attach components with value
    entity.set<Name>(data.name);
    entity.set<Position>(data.position);
    entity.set<Orientation>(data.orientation);
    entity.set<Scale>(data.scale);

    // attach or add optional components
    if (data.player)
    {
        entity.set<Player>(*data.player);
    }

    if (data.goal)
    {
        entity.add<Goal>();
    }

    if (data.mesh)
    {
        entity.set<Mesh>(*data.mesh);
    }

    if (data.texture)
    {
        entity.set<Texture>(*data.texture);
    }

    if (data.rotation)
    {
        entity.set<Rotation>(*data.rotation);
    }

    // store the id for scene ownership
    entities_.push_back(entity);

    // return the id so new object is instantly selected
    return entity.id();
}

bool GameWorld::readEntity(flecs::entity_t id, EntityData& data) const
{
    // check if id is ok
    if (!id || !world_.is_alive(id))
    {
        return false;
    }

    // All scene entities have Name and Position; internal Flecs entities do not.
    flecs::entity entity(world_.c_ptr(), id);

    // check if has name or pos (those are mandatory)
    if (!entity.has<Name>() || !entity.has<Position>())
    {
        return false;
    }

    data = {};
    // try_get returns a pointer or a null
    data.name = *entity.try_get<Name>();
    data.position = *entity.try_get<Position>();

    // Optional components may be absent. Dont retain a component pointer across edits.
    // this declares and tests a pointer in one go
    if (const auto* orientation = entity.try_get<Orientation>())
    {
        data.orientation = *orientation;
    }

    if (const auto* scale = entity.try_get<Scale>())
    {
        data.scale = *scale;
    }

    if (const auto* mesh = entity.try_get<Mesh>())
    {
        data.mesh = *mesh;
    }

    if (const auto* texture = entity.try_get<Texture>())
    {
        data.texture = *texture;
    }

    if (const auto* player = entity.try_get<Player>())
    {
        data.player = *player;
    }

    if (const auto* rotation = entity.try_get<Rotation>())
    {
        data.rotation = *rotation;
    }

    data.goal = entity.has<Goal>();

    return true;
}

// deletes whole ecs entity
bool GameWorld::erase(flecs::entity_t id)
{
    // searches active scene ids
    // lambda captures id by value, compares ids & returns a bool
    auto found = std::find_if(entities_.begin(), entities_.end(), [id](auto entity)
    {
        return entity.id() == id;
    });

    // if iterator is end(), then its not found in this scene
    if (found == entities_.end())
    {
        return false;
    }

    // still need 2 players + 1 goal
    // so we dont delete those
    if (found->has<Player>() || found->has<Goal>())
    {
        return false;
    }

    // the actual deletion
    found->destruct();
    // remove id from tracking vector
    entities_.erase(found);

    return true;
}

bool GameWorld::editEntity(flecs::entity_t id, const EntityData& data)
{
    // scan full vector until id match
    for (auto entity : entities_)
    {
        if (entity.id() != id)
        {
            continue;
        }

        // Name and transform are required; gameplay roles can't be changed for now. Maybe later
        entity.set<Position>(data.position);
        entity.set<Orientation>(data.orientation);
        entity.set<Scale>(data.scale);

        // Adding/removing components changes the matching Flecs archetype.
        if (data.mesh)
        {
            entity.set<Mesh>(*data.mesh);
        }
        else if (entity.has<Mesh>())
        {
            entity.remove<Mesh>();
        }

        if (data.texture)
        {
            entity.set<Texture>(*data.texture);
        }
        else if (entity.has<Texture>())
        {
            entity.remove<Texture>();
        }

        if (data.rotation)
        {
            entity.set<Rotation>(*data.rotation);
        }
        else if (entity.has<Rotation>())
        {
            entity.remove<Rotation>();
        }

        return true;
    }

    return false;
}

// live state back into scene data
SceneData GameWorld::snapshot(const std::string& sceneName) const
{
    // make new scenedata
    SceneData scene;
    //get name from caller
    scene.name = sceneName;

    // go through current scene ids
    for (auto entity : entities_)
    {
        // read each entity
        EntityData data;
        if (readEntity(entity.id(), data))
        {
            // move if successfull into the vector
            scene.entities.push_back(std::move(data));
        }
    }

    return scene;
}
