#pragma once

#include "viewport_target.hpp"
#include <imgui.h>
#include <cstddef>

// The rectangle is in imgui logical coordinates; the target uses framebuffer pixels.
struct SceneViewport
{
    ImVec2 origin{};
    ImVec2 size{};
    // if img was produced
    bool visible = false;
    // mouse interaction
    bool hovered = false;
    // keyboard movement
    bool focused = false;
};

bool drawDockspace(bool editing, bool dirty, const char* sceneName, std::size_t entityCount);
// BeginSceneViewport always opens an imgui window; pair with ImGui::End().
SceneViewport beginSceneViewport(ViewportTarget& target);
void drawViewportLabels(const SceneViewport& viewport, bool editing, bool multiplayer, bool dirty);
