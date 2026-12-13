#pragma once
#include "scene.hpp"
#include "player.hpp"
#include "game_settings.hpp"
#include <optional>
#include <vector>

// saving
// live ecs, editor state, game sttings --> SessionState
// saveSession()
// slot1.state.tmp
// rename tmp to slot1.state

// store editor camera, edit/play mode, dirty flag & playtest backuip
// State that matters for gameplay and the editor's play/stop workflow.
// Never save raw flecs handles, opengl ids, pointers or an imgui context.
struct EditorSession
{
    bool active = true;
    bool dirty = false;
    CameraPose camera{};
    std::optional<SceneData> previewBackup;
    int previewSceneIndex = -1;
};

// store live scene, current level index, all loaded level descriptions, editor session & game settings
struct SessionState
{
    int sceneIndex = 0;
    SceneData liveScene;
    std::vector<SceneData> levels;
    EditorSession editor;
    GameSettings settings;
};

// Versioned checkpoint separate from the level files. Decode into a candidate
// before replacing any live data.
// validate & write checkpoint to .state file
bool saveSession(const SessionState& state, const std::string& path, std::string& error);
// read & validate checkpoint before returning it
bool loadSession(const std::string& path, SessionState& state, std::string& error);
