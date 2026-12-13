// should just look at current game state and render it

#pragma once

#include "asset_cache.hpp"
#include "ecs_world.hpp"
#include "shader_reload.hpp"
#include "game_settings.hpp"

class Renderer
{
    public:
        // create shader program & gpu resources once
        bool initialize(AssetCache& assets);
        // check dependencies & try rebuild dirty shader programs
        void pollShaders();

        // return latest reload message for imgui
        const std::string& reloadStatus() const
        {
            return reloadStatus_;
        }

        // draw a player's view into one window rectangle
        // args:
        // xy - lower left origin of that window rectangle in framebuffer pixels.
        // width & height - size of rectangle above ^.
        // viewerIndex - 0 for P1, 1 for P2.
        // players - player states (both).
        // scene - current selected level
        // assets - preloaded objs
        // options - you're not gonna believe this, options
        // wordlTime - accumulated animation time (for rotating level objs for now)
        void drawViewport(int x, int y, int width, int height, int viewerIndex,
                          const GameWorld& ecs,
                          const AssetCache& assets, const RenderOptions& options,
                          const CameraPose* editorCamera = nullptr, flecs::entity_t selected = 0);

        // Mouse position uses framebuffer pixels, origin bottom left.
        flecs::entity_t pick(int pixelX, int pixelY, int width, int height,
                            const CameraPose& camera, const GameWorld& ecs,
                            const AssetCache& assets, const RenderOptions& options);

        static glm::mat4 projectionMatrix(int width, int height, const RenderOptions& options);

        void shutdown();

    private:
        // draw the level's objs using the chosen cached loader mesh.
        void drawWorld(const GameWorld& ecs, const AssetCache& assets,
                       const RenderOptions& options, bool shadow, int viewerIndex, flecs::entity_t selected = 0);
        // (try to) draw the other player
        void drawAvatar(const CameraPose& other, int playerIndex, bool shadow, const RenderOptions& options);
        // draw goal?... you know
        void drawGoal(const Position& goal, bool shadow, const RenderOptions& options);

        // probably shouldn't hard code but have no time
        ShaderDependencies worldShaders_{"shaders/a5.vert", "shaders/a5.frag"};
        ShaderDependencies pickShaders_{"shaders/editor_pick.vert", "shaders/editor_pick.frag"};
        std::string reloadStatus_ = "Shaders ready";

        gl::GLuint pickProgram_ = 0;
        gl::GLuint pickFramebuffer_ = 0;
        gl::GLuint pickColor_ = 0;
        gl::GLuint pickDepth_ = 0;
        gl::GLint pickMvp_ = -1, pickId_ = -1;
        gl::GLuint program_ = 0;

        Uniforms uniforms_{};
        GPU_Mesh floor_{};

        // to draw the players & goal lmao
        // Fallback geometry and look direction markers
        GPU_Mesh cube_{};
        gl::GLuint floorTexture_ = 0;
};
