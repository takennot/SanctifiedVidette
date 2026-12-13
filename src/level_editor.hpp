#pragma once

#include "renderer.hpp"
#include "editor_layout.hpp"
#include "scene.hpp"
#include "session_state.hpp"

#include <optional>
#include <string>
#include <vector>

// The editor owns its camera and selection
class LevelEditor
{
    public:
        bool active() const
        {
            return active_;
        }

        bool dirty() const
        {
            return dirty_;
        }

        flecs::entity_t selection() const
        {
            return selected_;
        }

        const CameraPose& camera() const
        {
            return camera_;
        }

        // copy editor current state to EditorSession struct
        EditorSession captureSession() const;
        // restore edito camera, mode, og playtest backup. Clear selection & gizmo
        void restoreSession(const EditorSession& state);
        void sceneChanged(const GameWorld& ecs);
        void toggle(GameWorld& ecs, const SceneCollection& scenes, int& sceneIndex);
        const SceneData& playScene(const SceneCollection& scenes, int index) const;
        void drawAssetBrowser(GameWorld& ecs, AssetCache& assets);
        void moveCamera(const PlayerCommand& command, float dt);

        // Returns a requested scene index, or -1. Save/reload operate on live ECS data.
        int drawPanel(GameWorld& ecs, AssetCache& assets, SceneCollection& scenes, int sceneIndex);
        void interactViewport(GameWorld& ecs, Renderer& renderer, const AssetCache& assets, const RenderOptions& options,
                              const SceneViewport& viewport, int width, int height);
        void handleShortcuts(GameWorld& ecs, SceneCollection& scenes, int sceneIndex, bool viewportFocused);

        void cancelViewportInteraction()
        {
            gizmoUsing_ = false;
        }

        bool gizmoUsing() const
        {
            return gizmoUsing_;
        }

        void setStatus(std::string message)
        {
            status_ = std::move(message);
        }

    private:
        // prevent int conversions & name collisions
        enum class Tool
        {
            Move, Rotate, Scale
        };

        // move, rotate, scale
        Tool tool_ = Tool::Move;

        // engine starts in edit mode
        bool active_ = true;
        // if unsaved changes
        bool dirty_ = false;
        // ongoing drag
        bool gizmoUsing_ = false;
        // prefs
        bool localAxes_ = false;
        bool snapping_ = false;

        // full flecs id, 0 is none
        flecs::entity_t selected_ = 0;
        // separate from ecs players
        CameraPose camera_{};
        // present during playtest
        std::optional<SceneData> previewBackup_;
        // records where it came from
        int previewSceneIndex_ = -1;
        // user feedback
        std::string status_ = "Select an entity or spawn a new one.";
        std::string spawnMesh_ = "cat";
        // hierarchy names
        char filter_[128]{};
        // asset names
        char assetFilter_[128]{};
        // selectable paths
        std::vector<std::string> texturePaths_;

        void refreshTextures();
        void spawnObject(GameWorld& ecs, const AssetCache& assets);
        void deleteSelected(GameWorld& ecs);
        void save(GameWorld& ecs, SceneCollection& scenes, int index);
        void reload(GameWorld& ecs, AssetCache& assets, SceneCollection& scenes, int index);
};
