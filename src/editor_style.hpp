#pragma once

#include <imgui.h>

// call once after imgui::createContext()
inline void applyEditorStyle()
{
    // take default dark as base
    ImGui::StyleColorsDark();

    // ref to current style
    ImGuiStyle& style = ImGui::GetStyle();

    // Spacing and shape.
    style.WindowPadding = ImVec2(12, 12);
    style.FramePadding = ImVec2(8, 5);
    // separate widgets
    style.ItemSpacing = ImVec2(8, 7);
    // affects trees
    style.ItemInnerSpacing = ImVec2(6, 5);
    style.CellPadding = ImVec2(8, 5);
    style.IndentSpacing = 18.0f;
    // round tf out of everything
    style.WindowRounding = 6.0f;
    style.ChildRounding = 5.0f;
    style.FrameRounding = 5.0f;
    style.PopupRounding = 6.0f;
    style.ScrollbarRounding = 8.0f;
    style.GrabRounding = 4.0f;
    style.TabRounding = 5.0f;
    style.SelectableRounding = 4.0f;
    style.MenuItemRounding = 4.0f;
    // thicknesses
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.PopupBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.TabBorderSize = 0.0f;
    style.TabBarBorderSize = 1.0f;
    style.TabBarOverlineSize = 2.0f;
    // affects split handles
    style.DockingSeparatorSize = 3.0f;
    style.ScrollbarSize = 11.0f;
    style.GrabMinSize = 10.0f;
    style.SeparatorTextBorderSize = 1.0f;
    // no img round, no img border so that it can fill its panel
    style.ImageRounding = 0.0f;
    style.ImageBorderSize = 0.0f;
    // I can AA the ui?? xDD
    style.AntiAliasedLines = true;
    style.AntiAliasedFill = true;

    // Convert 0 - 255 RGB values to imgui 0 - 1 range.
    const auto rgb = [](int red, int green, int blue, float alpha = 1.0f)
    {
        return ImVec4(red / 255.0f, green / 255.0f, blue / 255.0f, alpha);
    };

    // Main palette.
    const ImVec4 background = rgb(16, 17, 22);
    const ImVec4 panel = rgb(25, 27, 35);
    const ImVec4 field = rgb(36, 39, 49);
    const ImVec4 border = rgb(44, 47, 59);
    const ImVec4 hover = rgb(49, 52, 65);
    const ImVec4 selection = rgb(56, 48, 82);
    const ImVec4 accent = rgb(128, 104, 212);
    const ImVec4 accentHover = rgb(151, 129, 230);
    const ImVec4 accentActive = rgb(111, 88, 192);
    const ImVec4 accentLight = rgb(181, 164, 250);
    const ImVec4 text = rgb(231, 232, 240);
    const ImVec4 mutedText = rgb(146, 151, 167);

    // style colors array
    ImVec4* colors = style.Colors;

    // imguicol_* is an index
    // Text and window surfaces.
    // assign colors
    colors[ImGuiCol_Text] = text;
    colors[ImGuiCol_TextDisabled] = mutedText;
    colors[ImGuiCol_WindowBg] = panel;
    colors[ImGuiCol_ChildBg] = panel;
    colors[ImGuiCol_PopupBg] = rgb(29, 31, 40);
    colors[ImGuiCol_Border] = border;
    colors[ImGuiCol_BorderShadow] = rgb(0, 0, 0, 0.0f);
    colors[ImGuiCol_TitleBg] = background;
    colors[ImGuiCol_TitleBgActive] = panel;
    colors[ImGuiCol_TitleBgCollapsed] = background;
    colors[ImGuiCol_MenuBarBg] = background;

    // Input fields, sliders and buttons.
    colors[ImGuiCol_FrameBg] = field;
    colors[ImGuiCol_FrameBgHovered] = hover;
    colors[ImGuiCol_FrameBgActive] = selection;
    colors[ImGuiCol_CheckMark] = accentLight;
    colors[ImGuiCol_CheckboxSelectedBg] = selection;
    colors[ImGuiCol_SliderGrab] = accent;
    colors[ImGuiCol_SliderGrabActive] = accentHover;
    colors[ImGuiCol_Button] = field;
    colors[ImGuiCol_ButtonHovered] = selection;
    colors[ImGuiCol_ButtonActive] = accentActive;
    colors[ImGuiCol_InputTextCursor] = accentLight;
    colors[ImGuiCol_TextSelectedBg] = rgb(128, 104, 212, 0.35f);

    // Hierarchy, selections and separators.
    colors[ImGuiCol_Header] = selection;
    colors[ImGuiCol_HeaderHovered] = rgb(67, 57, 96);
    colors[ImGuiCol_HeaderActive] = rgb(82, 69, 119);
    colors[ImGuiCol_Separator] = border;
    colors[ImGuiCol_SeparatorHovered] = accent;
    colors[ImGuiCol_SeparatorActive] = accentHover;
    colors[ImGuiCol_TreeLines] = border;

    // Tabs and docking.
    colors[ImGuiCol_Tab] = background;
    colors[ImGuiCol_TabHovered] = selection;
    colors[ImGuiCol_TabSelected] = field;
    colors[ImGuiCol_TabSelectedOverline] = accentLight;
    colors[ImGuiCol_TabDimmed] = background;
    colors[ImGuiCol_TabDimmedSelected] = panel;
    colors[ImGuiCol_TabDimmedSelectedOverline] = border;
    colors[ImGuiCol_DockingPreview] = rgb(128, 104, 212, 0.55f);
    colors[ImGuiCol_DockingEmptyBg] = background;

    // Scrollbars and resize handles.
    colors[ImGuiCol_ScrollbarBg] = background;
    colors[ImGuiCol_ScrollbarGrab] = rgb(58, 61, 75);
    colors[ImGuiCol_ScrollbarGrabHovered] = rgb(83, 87, 105);
    colors[ImGuiCol_ScrollbarGrabActive] = accent;
    colors[ImGuiCol_ResizeGrip] = rgb(128, 104, 212, 0.16f);
    colors[ImGuiCol_ResizeGripHovered] = rgb(128, 104, 212, 0.65f);
    colors[ImGuiCol_ResizeGripActive] = accent;

    // Tables, plots and navigation.
    colors[ImGuiCol_TableHeaderBg] = field;
    colors[ImGuiCol_TableBorderStrong] = border;
    colors[ImGuiCol_TableBorderLight] = rgb(38, 40, 50);
    colors[ImGuiCol_TableRowBg] = rgb(25, 27, 35, 0.0f);
    colors[ImGuiCol_TableRowBgAlt] = rgb(36, 39, 49, 0.5f);
    colors[ImGuiCol_PlotLines] = accentLight;
    colors[ImGuiCol_PlotLinesHovered] = text;
    colors[ImGuiCol_PlotHistogram] = accent;
    colors[ImGuiCol_PlotHistogramHovered] = accentHover;
    colors[ImGuiCol_TextLink] = accentLight;
    colors[ImGuiCol_DragDropTarget] = accentLight;
    colors[ImGuiCol_DragDropTargetBg] = rgb(128, 104, 212, 0.15f);
    colors[ImGuiCol_UnsavedMarker] = rgb(235, 182, 104);
    colors[ImGuiCol_NavCursor] = accentLight;
    colors[ImGuiCol_NavWindowingHighlight] = accentLight;
    colors[ImGuiCol_NavWindowingDimBg] = rgb(0, 0, 0, 0.35f);
    colors[ImGuiCol_ModalWindowDimBg] = rgb(0, 0, 0, 0.6f);
}
