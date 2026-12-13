#pragma once

#include "glbinding/gl/functions.h"
#include <GLFW/glfw3.h>
#include <glbinding/gl/gl.h>
#include <glbinding/glbinding.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <imgui.h>
#include <ImGuizmo.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <stb_image.h>

#include <iostream>
#include <string>
#include <vector>
#include <algorithm>
#include <array>
#include <cmath>

#include "asset_cache.hpp"
#include "debug_ui.hpp"
#include "input.hpp"
#include "ecs_world.hpp"
#include "player.hpp"
#include "renderer.hpp"
#include "scene.hpp"
#include "level_editor.hpp"
#include "editor_layout.hpp"
#include "editor_style.hpp"
#include "editor_widgets.hpp"
#include "game_rules.hpp"
#include "code_reload.hpp"
#include "runtime_session.hpp"
#include <filesystem>

// todo:
// find a niche for this engine (simulation?)
// imgui attach & remove components in real time?
// use flecs scheduler & phases?
// use normal meshes for player & goal
// physics, collision, goal completion logic
// add roll to rotation
// asset references should be numeric instead of strings
// multithreading? xD
// gpu instancing?
// batching?

namespace
{
    void glfwErrorCallback(int code, const char* message)
    {
        std::cerr << "GLFW " << code << ": " << message << '\n';
    }

    void registerModels(AssetCache& assets)
    {
        assets.add("bunny", "assets/models/bunny.obj", "assets/textures/beastfur.png");
        assets.add("cat", "assets/models/cat.obj", "assets/textures/cat.png", "assets/models/cat.mtl");
        assets.add("fishclown", "assets/models/fishclown.obj", "assets/textures/clownfish.png", "assets/models/fishclown.mtl");
        assets.add("monkey", "assets/models/monkey.obj", "assets/textures/lizard_skin.png");
        assets.add("teapot", "assets/models/teapot.obj", "assets/textures/non_existent_texture.png");
    }

    void applyScene(const SceneCollection& scenes, int index, GameWorld& ecs, GLFWwindow* window)
    {
        // get scene data by its index
        const SceneData& scene = scenes.at(static_cast<std::size_t>(index));
        ecs.activate(scene);
        // set title to show the scene name
        glfwSetWindowTitle(window, ("Sanctified Vidette | " + scene.name).c_str());
    }
}

int main()
{
    glfwSetErrorCallback(glfwErrorCallback);

    if (!glfwInit())
    {
        return 1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    // 4x msaa
    glfwWindowHint(GLFW_SAMPLES, 4);
    // 8 bit stencil buffer for shadows
    glfwWindowHint(GLFW_STENCIL_BITS, 8);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);

    GLFWwindow* window = glfwCreateWindow(1920, 1080, "Sanctified Vidette", nullptr, nullptr);

    if (!window)
    {
        std::cerr << "Failed to create window\n";
        glfwTerminate();
        return 1;
    }

    // icon
    GLFWimage icon;

    icon.pixels = stbi_load("assets/engine/icons/blackhole.png", &icon.width, &icon.height, nullptr, 4);

    if (icon.pixels)
    {
        glfwSetWindowIcon(window, 1, &icon);
        stbi_image_free(icon.pixels);
    }

    glfwMakeContextCurrent(window);
    // vsync, swapping waits for monitor refresh
    glfwSwapInterval(1);

    // glbinding provides access to OpenGL functions
    glbinding::initialize(glfwGetProcAddress);

    AssetCache assets;
    Renderer renderer;

    if (!renderer.initialize(assets))
    {
        assets.clear();
        renderer.shutdown();
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    // cache of models
    registerModels(assets);
    SceneCollection scenes;
    std::string sceneError;

    // maybe don't preload in the future, but eh, works for now
    if (!scenes.load({"scenes/01_creature_gallery.cyno",
                      "scenes/02_fish_parade.cyno",
                      "scenes/03_teapot_trials.cyno"},
                       sceneError))
    {
        std::cerr << sceneError << '\n';
        assets.clear();
        renderer.shutdown();
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    // Load texture overrides once, before the first render. Validate mesh references.
    for (std::size_t s = 0; s < scenes.count(); ++s)
    {
        for (const auto& entity : scenes.at(s).entities)
        {
            if (entity.mesh && !assets.find(entity.mesh->model))
            {
                std::cerr << "Unknown model '" << entity.mesh->model << "' in scene '" << scenes.at(s).name << "'\n";
                assets.clear();
                renderer.shutdown();
                glfwDestroyWindow(window);
                glfwTerminate();
                return 1;
            }

            if (entity.texture && entity.texture->path != "default" && entity.texture->path != "none")
            {
                assets.loadOrGetTexture(entity.texture->path);
            }
        }
    }

    // create imgui, then inputsystem
    // attach input callbacks, then do the imgui glfw thingy
    // so that it can chain previous callbacks
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    ImGui::GetIO().IniFilename = "sanctified-layout-v2.ini";
    applyEditorStyle();
    const std::string iconAtlasPath = "assets/engine/icons/lucide/atlas.png";

    if (std::filesystem::exists(iconAtlasPath))
    {
        EditorWidgets::setIconAtlas(static_cast<ImTextureID>(assets.loadOrGetTexture(iconAtlasPath)));
    }

    // Optional font. Fallback to imgui default.
    if (std::filesystem::exists("assets/engine/fonts/Inter_28pt-Regular.ttf"))
    {
        ImGuiIO& io = ImGui::GetIO();
        if (auto* font = io.Fonts->AddFontFromFileTTF("assets/engine/fonts/Inter_28pt-Regular.ttf", 20.0f))
        {
            io.FontDefault = font;
        }
    }

    ImGuizmo::SetImGuiContext(ImGui::GetCurrentContext());
    // Register our callbacks first: imgui installs its own and chains ours.
    InputSystem inputs;
    inputs.attach(window);
    // true to install callbacks & chain ours
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 460 core");

    GameSettings settings;

    // GLFW callback -> InputState -> action -> request -> game logic.
    // Callbacks only set requests. They don't change players or render directly.
    struct ActionRequests
    {
        bool quit = false;
        bool toggleMultiplayer = false;
        bool toggleEditor = false;
        int selectScene = -1;
    } requests;

    std::string lastAction = "None";

    // get existing action system from inputsystem by ref
    InputActions& actions = inputs.actions();

    // register keys as actions
    // Global, even if imgui captures keys
    actions.bindKey("Quit", GLFW_KEY_ESCAPE, 0, true);
    actions.bindKey("ToggleMultiplayer", GLFW_KEY_F4);
    actions.bindKey("ToggleEditor", GLFW_KEY_F5, 0, true);
    actions.bindKey("Scene1", GLFW_KEY_F1);
    actions.bindKey("Scene2", GLFW_KEY_F2);
    actions.bindKey("Scene3", GLFW_KEY_F3);

    // subscribe
    // [&] captures outside variables (requests, lastAction) by ref so the listener can update values in main
    // not the best way to do it because of capture lifetime but good enough
    actions.onPress("Quit", [&]
        {
            requests.quit = true;
            lastAction = "Quit: pressed";
        });

    actions.onPress("ToggleEditor", [&]
        {
            requests.toggleEditor = true;
        });

    actions.onPress("ToggleMultiplayer", [&]
        {
            requests.toggleMultiplayer = true;
            lastAction = "ToggleMultiplayer: pressed";
        });

    actions.onRelease("ToggleMultiplayer", [&]
        {
            lastAction = "ToggleMultiplayer: released"; // Example of a release subscription
        });

    actions.onPress("Scene1", [&]
        {
            requests.selectScene = 0;
            lastAction = "Scene1: pressed";
        });

    actions.onPress("Scene2", [&]
        {
            requests.selectScene = 1;
            lastAction = "Scene2: pressed";
        });

    actions.onPress("Scene3", [&]
        {
            requests.selectScene = 2;
            lastAction = "Scene3: pressed";
        });

    // construct + activate world
    // create players, teleport them to spawn pos
    // get time. wordl time is separate time for animation, advances only when animation is enabled (can go forward & backward)
    GameWorld ecs;
    int sceneIndex = 0;
    applyScene(scenes, sceneIndex, ecs, window);
    LevelEditor editor;
    ViewportTarget viewportTarget;
    editor.sceneChanged(ecs);
    std::string displayedSceneName = scenes.at(sceneIndex).name;
    double lastTime = glfwGetTime();
    double nextReloadCheck = lastTime;
    CodeReload codeReload;
    RuntimeSession runtime;
    InputRecording& tape = runtime.tape();

    // frame order
    // Poll glfw events
    // Begin imgui frame
    // Draw debug ui (reads current ECS state)
    // Build FrameCommands, dispatch action requests
    // Apply quit / multiplayer requests
    // Select or reset scene if requested
    // Calculate animation factor
    // GameWorld::update (movement + rotation)
    // Clear oneshot requests
    // Draw viewport 0, optionally viewport 1
    // Draw imgui and present
    while (!glfwWindowShouldClose(window))
    {
        // this is where input state gets keyboard / mouse input
        glfwPollEvents();

        const double now = glfwGetTime();
        // Clamp large frame deltas after dragging/moving/minimizing the window
        // now - lastTime is elapsed seconds, so a huge pause/drag/minimize wont make the camera jump on next frame
        const float dt = std::clamp(static_cast<float>(now - lastTime), 0.0f, 0.05f);
        lastTime = now;

        // Safe reload boundary: no rendering or ECS query is in progress.
        if (now >= nextReloadCheck)
        {
            nextReloadCheck = now + 0.25;

            assets.pollChanges();
            renderer.pollShaders();

            // Replay must use the same gameplay code as the recording.
            if (!tape.busy())
            {
                codeReload.poll();
            }
        }

        // imgui
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        ImGuizmo::BeginFrame();

        const bool toolbarToggle = drawDockspace(editor.active(), editor.dirty(), scenes.at(sceneIndex).name.c_str(), ecs.entityCount());

        const bool sessionRestored = runtime.draw(ecs, editor, scenes, sceneIndex, settings, assets, renderer, codeReload);

        if (sessionRestored)
        {
            inputs.releaseMouse(window);
        }

        // Play mode disables editor changes.
        if (editor.active())
        {
            editor.drawAssetBrowser(ecs, assets);
        }
        else
        {
            if (ImGui::Begin("Asset Browser"))
            {
                ImGui::TextDisabled("Stop play mode to edit assets.");
            }

            ImGui::End();

            if (ImGui::Begin("Level Editor"))
            {
                ImGui::TextDisabled("Play-testing. Stop (F5) to resume editing.");
            }

            ImGui::End();

            if (ImGui::Begin("Inspector"))
            {
                ImGui::TextDisabled("Inspector is read-only during play mode.");
            }

            ImGui::End();
        }

        // draw debug ui returns one frame ui requests for things like scene selection and/or resetting players.
        // available in both modes.
        UiActions ui = drawDebugUI(settings, scenes, sceneIndex, assets, inputs, ecs, lastAction);

        if (editor.active())
        {
            const int editorScene = editor.drawPanel(ecs, assets, scenes, sceneIndex);

            if (editorScene >= 0)
            {
                ui.selectScene = editorScene;
            }
        }

        // exposes capture flags indicating if ui needs keyboard/mouse.
        // Begin the dockable scene window and queue its framebuffer texture.
        // The image will be drawn by imgui after the world is rendered below.
        const SceneViewport viewport = beginSceneViewport(viewportTarget);
        const ImGuiIO& io = ImGui::GetIO();

        const bool popupOpen = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
        const bool sceneFocused = viewport.visible && viewport.focused && !popupOpen;
        const bool sceneMouse = viewport.visible && viewport.hovered && !popupOpen;

        if (!sceneFocused)
        {
            inputs.releaseMouse(window);
        }


        // WantCaptureMouse is normally true over any docked window, including the scene image. Only the image itself may start camera look.
        const bool keyboardCaptured = !sceneFocused || io.WantTextInput || ImGui::IsAnyItemActive() || editor.gizmoUsing();
        const bool mouseCaptured = !sceneMouse || editor.gizmoUsing();
        // dispatches key actions, reads held input, samples the controller & returns commands for p1 & p2
        const FrameCommands cmd = inputs.buildCommands(window, dt, !editor.active() && settings.render.multiplayer, keyboardCaptured,
                                                       mouseCaptured, settings.gamepadForP2 && sceneFocused);

        // act on one frame action requests
        // Avoid losing edits when Escape or the window close button is pressed.
        if (requests.quit || glfwWindowShouldClose(window))
        {
            if (editor.dirty())
            {
                glfwSetWindowShouldClose(window, GLFW_FALSE);
                ImGui::OpenPopup("Quit without saving?");
            }
            else
            {
                glfwSetWindowShouldClose(window, GLFW_TRUE);
            }
        }

        if (ImGui::BeginPopupModal("Quit without saving?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted("Your scene has unsaved edits.");

            if (ImGui::Button("Discard and quit"))
            {
                glfwSetWindowShouldClose(window, GLFW_TRUE);
                ImGui::CloseCurrentPopup();
            }

            ImGui::SameLine();

            if (ImGui::Button("Cancel"))
            {
                ImGui::CloseCurrentPopup();
            }

            ImGui::EndPopup();
        }

        if (requests.toggleMultiplayer && !editor.active() && !tape.replaying() && !tape.paused() && !sessionRestored)
        {
            settings.render.multiplayer = !settings.render.multiplayer;
        }

        bool toggledEditor = !sessionRestored && (requests.toggleEditor || toolbarToggle);

        if (toggledEditor)
        {
            tape.stop();
            editor.toggle(ecs, scenes, sceneIndex);
            inputs.releaseMouse(window);

            if (!editor.active())
            {
                ImGui::SetWindowFocus("Scene Viewport");
            }
        }

        // game logic stuff - changes players, worldtime, active scene etc
        // if imgui reqested a scene, prefer that, otherwise use keyboard request
        int nextScene = ui.selectScene >= 0 ? ui.selectScene : requests.selectScene;

        // check if scene index is in range & different from current scene
        // save the new scene index
        // call applyscene
        // release mouse capture just in case
        if (!sessionRestored && !tape.busy() && !toggledEditor && nextScene >= 0 && nextScene < static_cast<int>(scenes.count()) && nextScene != sceneIndex)
        {
            if (editor.active() && editor.dirty())
            {
                editor.setStatus("Save or reload your edits before switching scenes.");
            }
            else
            {
                sceneIndex = nextScene;
                ecs.activate(editor.active() ? scenes.at(sceneIndex) : editor.playScene(scenes, sceneIndex));

                if (editor.active())
                {
                    editor.sceneChanged(ecs);
                }

                inputs.releaseMouse(window);
            }
        }

        // maybe move this after player update, otherwise they theoretically can move during the same frame if moving key was held.
        // but who cares
        if (ui.resetPlayers && !editor.active() && !tape.busy() && !sessionRestored && !toggledEditor)
        {
            ecs.resetPlayers(editor.playScene(scenes, sceneIndex));
        }

        const float animationFactor = settings.animate ? settings.animationSpeed * (settings.reverseAnimation ? -1.0f : 1.0f) : 0.0f;

        if (!toggledEditor && !sessionRestored && !tape.paused())
        {
            if (editor.active())
            {
                if (sceneFocused)
                {
                    editor.moveCamera(cmd.player[0], dt);
                }
            }
            else
            {
                // PLAY MODE
                // CALL ECS UPDATE TO APPLY FRAME MOVE / ROTATION
                // READ GOAL POS & PLAYER POS
                // IF REACH GG GO NEXT
                // IF NO NEXT, GG, GO EDIT
                // PROGRESS NOT SAVE DISK
                RecordedFrame frame{cmd, dt, animationFactor, settings.render.multiplayer,
                                    settings.animate, settings.reverseAnimation, settings.animationSpeed};
                if (tape.replaying())
                {
                    // The recorded dt and commands replace live input. The goal system below is still executed normally.
                    if (const auto recorded = tape.next())
                    {
                        frame = *recorded;
                    }

                    settings.render.multiplayer = frame.multiplayer;
                    settings.animate = frame.animate;
                    settings.reverseAnimation = frame.reverseAnimation;
                    settings.animationSpeed = frame.animationSpeed;
                }
                else if (tape.recording())
                {
                    tape.append(frame);
                }

                ecs.update(frame.commands, frame.multiplayer, frame.dt, frame.animationFactor, codeReload.function());
                // Only gameplay can complete a goal;
                // any active player may reach it.
                const Position goal = ecs.goalPosition();
                const Position playerOne = ecs.camera(0).position;
                const Position playerTwo = ecs.camera(1).position;

                if (anyActivePlayerReachedGoal(playerOne, playerTwo, goal, settings.render.multiplayer))
                {
                    inputs.releaseMouse(window);
                    const auto nextLevel = nextLevelAfterGoal(sceneIndex, scenes.count());

                    if (nextLevel)
                    {
                        sceneIndex = *nextLevel;
                        ecs.activate(editor.playScene(scenes, sceneIndex));
                        lastAction = "Goal reached - next level";
                    }
                    else
                    {
                        // At the last level, restore the original editing snapshot.
                        tape.stop();
                        editor.toggle(ecs, scenes, sceneIndex);
                        editor.setStatus("Final goal reached. Playtest complete!");
                        lastAction = "All levels completed";
                        toggledEditor = true;
                    }
                }

                tape.finishFrame();
            }
        }

        if (displayedSceneName != scenes.at(sceneIndex).name)
        {
            displayedSceneName = scenes.at(sceneIndex).name;
            glfwSetWindowTitle(window, ("Sanctified Vidette | " + displayedSceneName).c_str());
        }

        // after doing the one frame action, clear the requests so they won't happen in the next frame
        requests = {};
        // since line above resets selectScene to 0, we gotta set it to -1 here, so scene doesn't change
        requests.selectScene = -1;

        // A scene image may be docked, floating, hidden behind a tab, or resized.
        // Its framebuffer has its own pixel dimensions, independent of the window.
        // if visible retrieive target widht height
        // in edit mode copyu renderoptjons
        // g ijkpu78
        //
        if (viewport.visible)
        {
            const int sceneWidth = viewportTarget.width();
            const int sceneHeight = viewportTarget.height();

            if (editor.active())
            {
                // Match the existing solid, two sided picking pass.
                RenderOptions editorOptions = settings.render;
                editorOptions.cullFaces = false;
                editorOptions.polygonMode = 0;
                editorOptions.showNormals = false;
                editorOptions.textures = true;

                if (!toggledEditor && !sessionRestored)
                {
                    editor.interactViewport(ecs, renderer, assets, editorOptions, viewport, sceneWidth, sceneHeight);
                    editor.handleShortcuts(ecs, scenes, sceneIndex, sceneFocused);
                }

                viewportTarget.begin();
                renderer.drawViewport(0, 0, sceneWidth, sceneHeight, 0, ecs, assets, editorOptions, &editor.camera(), editor.selection());
            }
            else
            {
                viewportTarget.begin();

                if (settings.render.multiplayer)
                {
                    const int leftWidth = sceneWidth / 2;
                    renderer.drawViewport(0, 0, leftWidth, sceneHeight, 0, ecs, assets, settings.render);
                    renderer.drawViewport(leftWidth, 0, sceneWidth - leftWidth, sceneHeight, 1, ecs, assets, settings.render);
                }
                else
                {
                    renderer.drawViewport(0, 0, sceneWidth, sceneHeight, 0, ecs, assets, settings.render);
                }
            }

            viewportTarget.resolve();
            drawViewportLabels(viewport, editor.active(), settings.render.multiplayer, editor.dirty());
        }
        else
        {
            editor.cancelViewportInteraction();

            if (editor.active() && !toggledEditor && !sessionRestored)
            {
                editor.handleShortcuts(ecs, scenes, sceneIndex, false);
            }
        }
        // Scene Viewport
        ImGui::End();

        // get framebuffer pixel dimensions in case if windw resized
        int width = 0, height = 0;
        glfwGetFramebufferSize(window, &width, &height);

        // finish building imgui draw commands
        ImGui::Render();

        if (width > 0 && height > 0)
        {
            // restore a full window viewport before drawing imgui
            // otherwise after p2 view the ui might be draw into the wrong half
            // draw ui over the scene, then display finished frame by swapping buffers
            gl::glViewport(0, 0, width, height);
            gl::glDisable(gl::GL_SCISSOR_TEST);
            gl::glClearColor(0.06f, 0.06f, 0.07f, 1.0f);
            gl::glClear(gl::GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            glfwSwapBuffers(window);
        }
    }

    // Clean up
    inputs.releaseMouse(window);
    ImGui_ImplOpenGL3_Shutdown();
    // restores our callbacks before detach()
    ImGui_ImplGlfw_Shutdown();
    inputs.detach(window);
    ImGui::DestroyContext();
    viewportTarget.shutdown();
    assets.clear();
    renderer.shutdown();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
