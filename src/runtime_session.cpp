#include "runtime_session.hpp"
#include "asset_cache.hpp"
#include "ecs_world.hpp"
#include "level_editor.hpp"
#include "renderer.hpp"
#include "code_reload.hpp"
#include <imgui.h>
#include <filesystem>

SessionState RuntimeSession::capture(const GameWorld& ecs, const LevelEditor& editor,
                                     const SceneCollection& scenes, int index, const GameSettings& settings) const
{
    SessionState state;
    state.sceneIndex = index;
    state.liveScene = ecs.snapshot(scenes.at(index).name);
    state.editor = editor.captureSession();
    state.settings = settings;

    for (std::size_t i = 0; i < scenes.count(); ++i)
    {
        state.levels.push_back(scenes.at(i));
    }

    return state;
}

bool RuntimeSession::restore(const SessionState& state, GameWorld& ecs, LevelEditor& editor,
                             SceneCollection& scenes, int& index, GameSettings& settings, AssetCache& assets)
{
    if (state.levels.size() != scenes.count())
    {
        status_ = "Checkpoint level count does not match project";
        return false;
    }

    auto validAssets = [&](const SceneData& scene)
    {
        for (const auto& entity : scene.entities)
        {
            if (entity.mesh && !assets.find(entity.mesh->model))
            {
                status_ = "Missing mesh: " + entity.mesh->model;
                return false;
            }
        }

        return true;
    };

    if (!validAssets(state.liveScene) || (state.editor.previewBackup && !validAssets(*state.editor.previewBackup)))
    {
        return false;
    }

    for (const auto& level : state.levels)
    {
        if (!validAssets(level))
        {
            return false;
        }
    }

    auto prepareTextures = [&](const SceneData& scene)
    {
        for (const auto& entity : scene.entities)
        {
            if (entity.texture && entity.texture->path != "default" && entity.texture->path != "none")
            {
                assets.loadOrGetTexture(entity.texture->path);
            }
        }
    };

    prepareTextures(state.liveScene);

    if (state.editor.previewBackup)
    {
        prepareTextures(*state.editor.previewBackup);
    }

    for (const auto& level : state.levels)
    {
        prepareTextures(level);
    }

    for (std::size_t i = 0; i < scenes.count(); ++i)
    {
        scenes.replace(i, state.levels[i]);
    }

    ecs.activate(state.liveScene);
    index = state.sceneIndex;
    settings = state.settings;

    // The disk level files may have been saved since the checkpoint. Force confirmation before discarding the restored editor state, even if it
    // was clean when captured. (Play mode preserves this flag until Stop.)
    auto restored = state.editor;
    restored.dirty = true;
    editor.restoreSession(restored);

    return true;
}

bool RuntimeSession::draw(GameWorld& ecs, LevelEditor& editor, SceneCollection& scenes,
                          int& index, GameSettings& settings, AssetCache& assets,
                          const Renderer& renderer, const CodeReload& code)
{
    bool replaced = false;
    ImGui::SetNextWindowSize(ImVec2(420, 400), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Runtime / Hot Reload"))
    {
        ImGui::TextWrapped("%s", renderer.reloadStatus().c_str());
        ImGui::TextWrapped("%s", assets.reloadStatus().c_str());
        ImGui::TextWrapped("%s", code.status().c_str());
        ImGui::TextDisabled("File checks every 0.25 sec; changes must stabilize");
        ImGui::SeparatorText("Checkpoint");
        const char* slots[] = {"Slot 1", "Slot 2", "Slot 3"};
        ImGui::Combo("Slot", &slot_, slots, 3);
        const std::string path = "checkpoints/slot" + std::to_string(slot_ + 1) + ".state";
        ImGui::BeginDisabled(editor.gizmoUsing());

        if (ImGui::Button("Save state"))
        {
            std::error_code ec;
            std::filesystem::create_directories("checkpoints", ec);
            std::string error;

            if (!ec && saveSession(capture(ecs, editor, scenes, index, settings), path, error))
            {
                status_ = "Saved " + path;
            }
            else
            {
                status_ = ec ? ec.message() : error;
            }
        }

        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(tape_.busy() || editor.gizmoUsing());

        if (ImGui::Button("Restore state"))
        {
            ImGui::OpenPopup("Restore checkpoint?");
        }

        ImGui::EndDisabled();

        if (ImGui::BeginPopupModal("Restore checkpoint?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted("Replace the current session, including unsaved edits?");

            if (ImGui::Button("Restore"))
            {
                SessionState candidate;
                std::string error;

                if (!loadSession(path, candidate, error))
                {
                    status_ = error;
                }
                else if (restore(candidate, ecs, editor, scenes, index, settings, assets))
                {
                    replaced = true;
                    status_ = "Restored " + path;
                }

                ImGui::CloseCurrentPopup();
            }

            ImGui::SameLine();

            if (ImGui::Button("Cancel"))
            {
                ImGui::CloseCurrentPopup();
            }

            ImGui::EndPopup();
        }

        ImGui::SeparatorText("Input recording");
        ImGui::BeginDisabled(editor.active() || tape_.busy() || replaced);

        if (ImGui::Button("Start recording"))
        {
            recordingStart_ = capture(ecs, editor, scenes, index, settings);
            recordedGeneration_ = code.generation();
            tape_.start();
            status_ = "Recording gameplay commands. Stop recording before changing levels manually.";
            ImGui::SetWindowFocus("Scene Viewport");
        }

        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!tape_.recording());

        if (ImGui::Button("Stop recording"))
        {
            tape_.stop();
            status_ = "Recording saved in memory";
        }

        ImGui::EndDisabled();

        const bool compatible = recordedGeneration_ == code.generation();
        ImGui::BeginDisabled(!recordingStart_ || !tape_.count() || tape_.recording() || tape_.replaying() || !compatible || replaced);

        if (ImGui::Button("Replay from start"))
        {
            ImGui::OpenPopup("Replay recording?");
        }

        ImGui::EndDisabled();

        if (ImGui::BeginPopupModal("Replay recording?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted("Restore the recording's starting state and replace current edits?");

            if (ImGui::Button("Replay"))
            {
                // The code may have changed while the confirmation popup was open.
                if (recordingStart_ && recordedGeneration_ == code.generation() &&
                    restore(*recordingStart_, ecs, editor, scenes, index, settings, assets) && tape_.replay())
                {
                    replaced = true;
                    status_ = "Replaying recorded commands";
                }
                else
                {
                    status_ = "Recording could not be replayed";
                }

                ImGui::CloseCurrentPopup();
            }

            ImGui::SameLine();

            if (ImGui::Button("Cancel"))
            {
                ImGui::CloseCurrentPopup();
            }

            ImGui::EndPopup();
        }

        ImGui::SameLine();
        ImGui::BeginDisabled(!tape_.replaying() && !tape_.paused());

        if (ImGui::Button("Resume live"))
        {
            tape_.stop();
            status_ = "Live input resumed";
        }

        ImGui::EndDisabled();

        if (!compatible && tape_.count())
        {
            ImGui::TextWrapped("Recording belongs to an earlier player-code version. Record again.");
        }

        // guess who is back, its your nightmare - nested terniary
        const char* mode = tape_.recording() ? "Recording" : tape_.replaying() ? "Replaying" : tape_.paused() ? "Finished / paused" : "Idle";

        ImGui::Text("%s | %zu frames | %.2f sec", mode, tape_.count(), tape_.duration());

        if (tape_.replaying() || tape_.paused())
        {
            ImGui::Text("Frame %zu / %zu", tape_.cursor(), tape_.count());
        }

        if (tape_.busy())
        {
            ImGui::TextWrapped("Manual level changes and resets are locked; native code reload is deferred.");
        }

        ImGui::TextWrapped("%s", status_.c_str());
    }

    ImGui::End();

    return replaced;
}
