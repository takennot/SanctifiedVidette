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
        // ref to inputrecording obj
        InputRecording& tape()
        {
            return tape_;
        }

        // draw checkpoint & recording controls
        // handle button presses
        // display reload messages
        // Returns true if the live world was replaced; skip simulation that frame.
        bool draw(GameWorld& ecs, LevelEditor& editor, SceneCollection& scenes,
                  int& index, GameSettings& settings, AssetCache& assets,
                  const Renderer& renderer, const CodeReload& code);
    private:
        // collect live ecs data, editor state, level descriptions, settings into SessionState
        SessionState capture(const GameWorld& ecs, const LevelEditor& editor,
                             const SceneCollection& scenes, int index, const GameSettings& settings) const;

        // validate assets, recreate ecs entities, restore saved settings & editor state
        bool restore(const SessionState& state, GameWorld& ecs, LevelEditor& editor,
                     SceneCollection& scenes, int& index, GameSettings& settings, AssetCache& assets);

        // recorded input frames
        InputRecording tape_;

        // snapshot of engine before recording began
        std::optional<SessionState> recordingStart_;
        // whiuch version of gameplay code was used during recording
        std::uint64_t recordedGeneration_ = 0;
        // iumgui
        std::string status_ = "Ready";

        // checkpont slot
        int slot_ = 0;
};
