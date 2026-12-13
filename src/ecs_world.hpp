#pragma once
#include "scene.hpp"
#include "player.hpp"
#include "player_logic_api.hpp"
#include <flecs.h>
#include <array>
#include <vector>
#include <stdexcept>
#include <utility>

// The world owns live components. Only cached queries.
class GameWorld
{
    public:
        GameWorld();
        // create scene's live entities & destroy old ones
        void activate(const SceneData& scene);
        flecs::entity_t spawn(const EntityData& data);
        bool erase(flecs::entity_t id);
        bool readEntity(flecs::entity_t idk, EntityData& data) const;
        bool editEntity(flecs::entity_t id, const EntityData& data);
        SceneData snapshot(const std::string& sceneName) const;

        const std::vector<flecs::entity>& entities() const
        {
            return entities_;
        }

        // copy spawn data back to existing player components
        void resetPlayers(const SceneData& scene);
        // movement & rotation
        void update(const FrameCommands& commands, bool multiplayer, float dt, float animationFactor, PlayerLogicFunction logic = nullptr);
        // get snapshot of one player's position & orientation
        CameraPose camera(int index) const;
        // get goal coords
        Position goalPosition() const;

        // get amount of entities
        std::size_t entityCount() const
        {
            return entities_.size();
        }

        // for other code to process matching components without exposing entire world.
        // basically: accept a callable (like a function or lambda) and pass it to the flecs query
        // for each matching renderable entity - call supplied function with its components
        template<class F>
        void eachRenderable(F&& f) const
        {
            renderables_.each(std::forward<F>(f));
        }

        template<class F>
        void eachNamed(F&& f) const
        {
            names_.each(std::forward<F>(f));
        }

    private:
        // object that owns & manages ecs storage.
        // creates entities, registers components, stores component instances & supports queries.
        // 1 GameWorld = 1 Flecs world
        flecs::world world_;
        // flecs::entity is an id to an entity in that world.
        // entities_ stores all ids of all currently active scene entities
        // used to know which entities belong to active scene so we can destroy them when switchign scenes
        std::vector<flecs::entity> entities_;
        // for updating players & resetting them
        flecs::query<Position, Orientation, const Player> players_;
        // for reading player's camera pose
        flecs::query<const Position, const Orientation, const Player> cameras_;
        // for modifying current yaw according to rotation speed
        flecs::query<Orientation, const Rotation> rotating_;
        // for reading data needed to draw a scene model
        flecs::query<const Position, const Orientation, const Scale, const Mesh> renderables_;
        // for reading goal coords
        flecs::query<const Position> goals_;
        // for displaying entity names
        flecs::query<const Name> names_;
};
