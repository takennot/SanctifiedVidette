#pragma once

#include <imgui.h>

// call once after imgui::createContext()
inline void applyEditorStyle()
{
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();

    // spacing & shape
    style.WindowPadding = ImVec2(12, 12);
}
