#include "editor_layout.hpp"
#include "editor_widgets.hpp"
#include <imgui_internal.h>
#include <cmath>

bool drawDockspace(bool editing, bool dirty, const char* sceneName, std::size_t entityCount)
{
    // stable ID so imgui can restore the user's layout from its ini file.
    // got the number from random.org lol
    // id reqs - non-zero, doesnt collide
    // could use "normal" imgui way - const ImGuiID dockspace = ImGui::GetID("MainDockSpace");
    constexpr ImGuiID dockspace = 0x53564437;
    ImGuiViewport* mainViewport = ImGui::GetMainViewport();

    bool resetLayout = false;
    bool togglePlay = false;

    // the top strip
    // play disabled when playing
    // stop disabled when editing
    if (ImGui::BeginMainMenuBar())
    {
        // sets a bool
        if (ImGui::BeginMenu("Layout"))
        {
            resetLayout = ImGui::MenuItem("Reset docking layout");
            ImGui::EndMenu();
        }

        ImGui::SameLine();
        ImGui::BeginDisabled(!editing);

        // editor widgets has icon support, returns normal click event
        if (EditorWidgets::button("Play", EditorWidgets::Icon::Play, "Playtest the scene (F5). Edits are preserved.", editing))
        {
            togglePlay = true;
        }

        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(editing);

        if (EditorWidgets::button("Stop", EditorWidgets::Icon::Stop, "Stop playtesting and restore the editing snapshot (F5).", !editing))
        {
            togglePlay = true;
        }

        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.71f,0.64f,0.98f,1), "%s", editing ? "EDIT MODE" : "PLAY MODE");
        ImGui::EndMainMenuBar();
    }

    // Reserve the bottom of the main viewport before building its dockspace.
    // flgas are - no docking, no scrolling, no focus grabbing, ini persistence
    const ImGuiWindowFlags statusFlags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoFocusOnAppearing;

    // reserve space at the edge of main viewport
    if (ImGui::BeginViewportSideBar("##EditorStatus", mainViewport, ImGuiDir_Down, ImGui::GetFrameHeight(), statusFlags))
    {
        if (ImGui::BeginMenuBar())
        {
            // show scene title, show if dirty
            ImGui::Text("%s%s", sceneName, dirty ? " *" : "");
            ImGui::SameLine();
            ImGui::TextDisabled("|");
            ImGui::SameLine();
            // entities count
            ImGui::Text("Entities: %zu", entityCount);
            ImGui::SameLine();
            const float fps = ImGui::GetIO().Framerate;
            // + fps + ms
            // 1000 / fps is fps to approx ms per frame, 60 fps is 16.67 ms
            ImGui::Text(" | %.1f FPS  |  %.2f ms", fps, fps > 0.0f ? 1000.0f / fps : 0.0f);
            ImGui::EndMenuBar();
        }
    }

    ImGui::End();

    // default docking layout / reset
    // only build if reset or no existing node
    if (resetLayout || !ImGui::DockBuilderGetNode(dockspace))
    {
        // remove & readd dock node
        ImGui::DockBuilderRemoveNode(dockspace);
        ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
        // size to main viewport work area
        ImGui::DockBuilderSetNodeSize(dockspace, mainViewport->WorkSize);

        ImGuiID center = dockspace;
        // split left 21%, right 32%, center down 28%
        ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.21f, nullptr, &center);
        ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.32f, nullptr, &center);
        ImGuiID debug = ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, 0.52f, nullptr, &right);

        // returns node for requested side & write remainder
        ImGuiID browser = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.28f, nullptr, &center);
        // dock by titles
        // careful when changing window titles!
        ImGui::DockBuilderDockWindow("Asset Browser", browser);
        ImGui::DockBuilderDockWindow("Level Editor", left);
        ImGui::DockBuilderDockWindow("Scene Viewport", center);
        ImGui::DockBuilderDockWindow("Inspector", right);
        ImGui::DockBuilderDockWindow("Sanctified Vidette", debug);
        ImGui::DockBuilderDockWindow("Runtime / Hot Reload", debug);
        // complete
        ImGui::DockBuilderFinish(dockspace);
    }

    // submit dockspace every frame
    ImGui::DockSpaceOverViewport(dockspace, mainViewport);
    return togglePlay;
}

// create img, capture its bounds
SceneViewport beginSceneViewport(ViewportTarget& target)
{
    SceneViewport viewport;
    // temp remove padding & img border so texture fills content area
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    // disable scrolling so camera mouse does not scroll the scene
    const bool open = ImGui::Begin("Scene Viewport", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();

    if (!open)
    {
        return viewport;
    }

    const ImGuiIO& io = ImGui::GetIO();

    if (io.DisplaySize.x <= 0 || io.DisplaySize.y <= 0)
    {
        return viewport;
    }

    // read this for logical size
    const ImVec2 available = ImGui::GetContentRegionAvail();
    // read this for dpi
    const ImVec2 framebufferScale = io.DisplayFramebufferScale;
    const int width = static_cast<int>(std::round(available.x * framebufferScale.x));
    const int height = static_cast<int>(std::round(available.y * framebufferScale.y));

    if (width < 2 || height < 2)
    {
        return viewport;
    }

    if (!target.resize(width, height))
    {
        ImGui::TextUnformatted("Could not allocate scene framebuffer.");
        return viewport;
    }

    // opengl textures start at the bottom-left. imgui images start at the top-left.
    const ImTextureID textureId = static_cast<ImTextureID>(target.texture());
    ImGui::PushStyleVar(ImGuiStyleVar_ImageBorderSize, 0.0f);
    ImGui::Image(textureId, available, ImVec2(0, 1), ImVec2(1, 0));
    ImGui::PopStyleVar();
    viewport.origin = ImGui::GetItemRectMin();
    const ImVec2 end = ImGui::GetItemRectMax();
    viewport.size = ImVec2(end.x - viewport.origin.x, end.y - viewport.origin.y);
    viewport.visible = true;
    viewport.hovered = ImGui::IsItemHovered();

    // rmb camera look should focus the scene like a left click
    if (viewport.hovered && (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Right)))
    {
        ImGui::SetWindowFocus();
    }

    viewport.focused = ImGui::IsWindowFocused();
    return viewport;
}

// replacing the previous overlay
void drawViewportLabels(const SceneViewport& viewport, bool editing, bool multiplayer, bool dirty)
{
    if (!viewport.visible)
    {
        return;
    }

    // instead of previous GetForegroundDrawList (tied to glfw dimensions)
    // use current scene viewports draw list
    ImDrawList* draw = ImGui::GetWindowDrawList();
    // clip to img rect
    const ImVec2 origin = viewport.origin;
    const ImVec2 end(origin.x + viewport.size.x, origin.y + viewport.size.y);
    draw->PushClipRect(origin, end, true);
    // offset by 12pixels
    draw->AddText(ImVec2(origin.x + 12, origin.y + 12), IM_COL32_WHITE, editing ? "EDIT MODE | F5: Play" : (dirty ? "PLAY MODE | F5: Return to unsaved edits" : "PLAY MODE | F5: Edit"));

    if (!editing)
    {
        draw->AddText(ImVec2(origin.x + 12, end.y - 29), IM_COL32(80, 190, 255, 255), "PLAYER 1");

        // if p2, draw vertical line + p2 label
        if (multiplayer)
        {
            const float middle = origin.x + viewport.size.x * 0.5f;
            draw->AddLine(ImVec2(middle, origin.y), ImVec2(middle, end.y), IM_COL32(220, 220, 220, 180), 2.0f);
            draw->AddText(ImVec2(middle + 12, end.y - 29), IM_COL32(255, 160, 80, 255), "PLAYER 2");
        }
    }

    // restore the draw list clip stack
    draw->PopClipRect();
}
