#include "editor_layout.hpp"
#include "editor_widgets.hpp"
#include <imgui_internal.h>
#include <cmath>

bool drawDockspace(bool editing, bool dirty, const char* sceneName, std::size_t entityCount)
{
    // stable ID so imgui can restore the user's layout from its ini file.
    constexpr ImGuiID dockspace = 0x53564437;
    ImGuiViewport* mainViewport = ImGui::GetMainViewport();

    bool resetLayout = false;
    bool togglePlay = false;

    if (ImGui::BeginMainMenuBar())
    {
        if (ImGui::BeginMenu("Layout"))
        {
            resetLayout = ImGui::MenuItem("Reset docking layout");
            ImGui::EndMenu();
        }

        ImGui::SameLine();
        ImGui::BeginDisabled(!editing);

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
    const ImGuiWindowFlags statusFlags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoFocusOnAppearing;

    if (ImGui::BeginViewportSideBar("##EditorStatus", mainViewport, ImGuiDir_Down, ImGui::GetFrameHeight(), statusFlags))
    {
        if (ImGui::BeginMenuBar())
        {
            ImGui::Text("%s%s", sceneName, dirty ? " *" : "");
            ImGui::SameLine();
            ImGui::TextDisabled("|");
            ImGui::SameLine();
            ImGui::Text("Entities: %zu", entityCount);
            ImGui::SameLine();
            const float fps = ImGui::GetIO().Framerate;
            ImGui::Text(" | %.1f FPS  |  %.2f ms", fps, fps > 0.0f ? 1000.0f / fps : 0.0f);
            ImGui::EndMenuBar();
        }
    }

    ImGui::End();

    if (resetLayout || !ImGui::DockBuilderGetNode(dockspace))
    {
        ImGui::DockBuilderRemoveNode(dockspace);
        ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockspace, mainViewport->WorkSize);

        ImGuiID center = dockspace;
        ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.21f, nullptr, &center);
        ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.32f, nullptr, &center);
        ImGuiID debug = ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, 0.52f, nullptr, &right);

        ImGuiID browser = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.28f, nullptr, &center);
        ImGui::DockBuilderDockWindow("Asset Browser", browser);
        ImGui::DockBuilderDockWindow("Level Editor", left);
        ImGui::DockBuilderDockWindow("Scene Viewport", center);
        ImGui::DockBuilderDockWindow("Inspector", right);
        ImGui::DockBuilderDockWindow("Sanctified Vidette", debug);
        ImGui::DockBuilderFinish(dockspace);
    }

    ImGui::DockSpaceOverViewport(dockspace, mainViewport);
    return togglePlay;
}

SceneViewport beginSceneViewport(ViewportTarget& target)
{
    SceneViewport viewport;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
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

    const ImVec2 available = ImGui::GetContentRegionAvail();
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

void drawViewportLabels(const SceneViewport& viewport, bool editing, bool multiplayer, bool dirty)
{
    if (!viewport.visible)
    {
        return;
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 origin = viewport.origin;
    const ImVec2 end(origin.x + viewport.size.x, origin.y + viewport.size.y);
    draw->PushClipRect(origin, end, true);
    draw->AddText(ImVec2(origin.x + 12, origin.y + 12), IM_COL32_WHITE, editing ? "EDIT MODE | F5: Play" : (dirty ? "PLAY MODE | F5: Return to unsaved edits" : "PLAY MODE | F5: Edit"));

    if (!editing)
    {
        draw->AddText(ImVec2(origin.x + 12, end.y - 29), IM_COL32(80, 190, 255, 255), "PLAYER 1");
        if (multiplayer)
        {
            const float middle = origin.x + viewport.size.x * 0.5f;
            draw->AddLine(ImVec2(middle, origin.y), ImVec2(middle, end.y), IM_COL32(220, 220, 220, 180), 2.0f);
            draw->AddText(ImVec2(middle + 12, end.y - 29), IM_COL32(255, 160, 80, 255), "PLAYER 2");
        }
    }

    draw->PopClipRect();
}
