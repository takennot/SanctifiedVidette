#pragma once

#include "session_state.hpp"
#include "input_recording.hpp"

#include <string>
#include <cstdint>

class GameWorld;
class LevelEditor;
class AssetCache;
class Renderer;
class CodeReload;

// Owns the checkpoint UI and one in-memory input recording. State stays in
// the host process; neither gameplay code reload nor replay owns Flecs/GL.
class RuntimeSession
{
    public:
        InputRecording& tape()
        {
            return tape_;
        }

        // Returns true if the live world was replaced; skip simulation that frame.
        bool draw(GameWorld& ecs, LevelEditor& editor, SceneCollection& scenes,
                  int& index, GameSettings& settings, AssetCache& assets,
                  const Renderer& renderer, const CodeReload& code);
    private:
        SessionState capture(const GameWorld& ecs, const LevelEditor& editor,
                             const SceneCollection& scenes, int index, const GameSettings& settings) const;

        bool restore(const SessionState& state, GameWorld& ecs, LevelEditor& editor,
                     SceneCollection& scenes, int& index, GameSettings& settings, AssetCache& assets);

        InputRecording tape_;

        std::optional<SessionState> recordingStart_;
        std::uint64_t recordedGeneration_ = 0;
        std::string status_ = "Ready";

        int slot_ = 0;
};
