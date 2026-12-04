#pragma once
#include <imgui.h>
#include <algorithm>
#include <string>

// helpers
namespace EditorWidgets
{
    // Lucide svg artwork packed into a single texture atlas.
    // The fallback glyphs work even if file is missing.
    // atlas is 4col / 3 row
    // to get col - index % 4
    // to get row index / 4
    // when adding icon, keep enum order & atlas packing consistent
    enum class Icon { Play, Stop, Plus, Minus, Box, Target, User, Image, Save, Trash, Check };
    inline ImTextureID iconAtlas = 0;

    inline void setIconAtlas(ImTextureID texture)
    {
        iconAtlas = texture;
    }

    inline void drawIcon(ImDrawList* draw, Icon icon, ImVec2 origin, float size, ImU32 color)
    {
        if (iconAtlas)
        {
            // Atlas order matches the Icon enum. stb flips the png before upload.
            const int index = static_cast<int>(icon);
            const float u = static_cast<float>(index % 4) / 4.0f;
            const float v = 1.0f - static_cast<float>(index / 4) / 3.0f;
            // select one cell & draw it in requested square with tint
            draw->AddImage(iconAtlas, origin, ImVec2(origin.x + size, origin.y + size), ImVec2(u, v), ImVec2(u + 0.25f, v - 1.0f/3.0f), color);
            return;
        }

        // if atlas id is 0, use these
        const float unit = size / 24.0f;
        auto point = [&](float x, float y)
        {
            return ImVec2(origin.x + x * unit, origin.y + y * unit);
        };

        auto line = [&](float x, float y, float x2, float y2)
        {
            draw->AddLine(point(x, y), point(x2, y2), color, 1.8f);
        };

        auto circle = [&](float x, float y, float r)
        {
            draw->AddCircle(point(x, y), r * unit, color, 0, 1.8f);
        };

        auto rect = [&](float x, float y, float x2, float y2)
        {
            draw->AddRect(point(x, y), point(x2, y2), color, 2.0f * unit, 1.8f, 0);
        };

        switch (icon)
        {
            case Icon::Play:
                line(6,3,20,12);
                line(20,12,6,21);
                line(6,21,6,3);
                break;
            case Icon::Stop:
                rect(4,4,20,20);
                break;
            case Icon::Plus:
                line(12,5,12,19);
                line(5,12,19,12);
                break;
            case Icon::Minus:
                line(5,12,19,12);
                break;
            case Icon::Box:
                line(12,2,21,7);
                line(21,7,21,17);
                line(21,17,12,22);
                line(12,22,3,17);
                line(3,17,3,7);
                line(3,7,12,2);
                line(3,7,12,12);
                line(21,7,12,12);
                line(12,12,12,22);
                break;
            case Icon::Target:
                circle(12,12,10);
                circle(12,12,6);
                circle(12,12,2);
                break;
            case Icon::User:
                circle(12,7,4);
                draw->AddBezierCubic(point(4, 21), point(4, 11),point(20, 11),point(20, 21), color, 1.8f);
                break;
            case Icon::Image:
                rect(3,3,21,21);
                circle(8.5f,8.5f,1.5f);
                line(3,17,10,10);
                line(10,10,21,21);
                break;
            case Icon::Save:
                rect(3,3,21,21);
                rect(7,3,17,9);
                rect(7,14,17,21);
                break;
            case Icon::Trash:
                line(3,6,21,6);
                line(9,6,9,3);
                line(9,3,15,3);
                line(15,3,15,6);
                rect(5,6,19,21);
                line(10,10,10,17);
                line(14,10,14,17);
                break;
            case Icon::Check:
                line(5,12,10,17);
                line(10,17,20,7);
                break;
        }
    }

    // cal this right after a widget, if another item, it would attach to that item instead
    inline void tooltip(const char* text)
    {
        // is item hovered (previous widget)
        // delay normal avoids flickering
        // allow when disabled keeps tooltips on disabled controls
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_AllowWhenDisabled))
        {
            // create tooltip
            ImGui::BeginTooltip();
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24.0f);
            ImGui::TextUnformatted(text);
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
    }

    // keep imgui but add icons
    inline bool button(const char* label, Icon icon, const char* help, bool primary = false)
    {
        const float size = ImGui::GetFontSize();
        const ImVec2 padding = ImGui::GetStyle().FramePadding;

        if (primary)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.43f, 0.32f, 0.73f, 1));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.54f, 0.43f, 0.83f, 1));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.36f, 0.27f, 0.64f, 1));
        }

        // create id scope so that multiple buttons with internal name ##iconButton dont conflict
        // ## hides the visible part of the lable
        // button width is label text + font size icon + 8 gap + horizontal padding on both sides
        ImGui::PushID(label);
        const bool clicked = ImGui::Button("##iconButton", ImVec2(ImGui::CalcTextSize(label).x + size + 8 + padding.x * 2, 0));
        // get top left of the actual button
        const ImVec2 min = ImGui::GetItemRectMin();
        const ImU32 textColor = ImGui::GetColorU32(ImGuiCol_Text);
        // draw icon & text into same window draw list
        drawIcon(ImGui::GetWindowDrawList(), icon, ImVec2(min.x + padding.x, min.y + padding.y), size, textColor);
        ImGui::GetWindowDrawList()->AddText(ImVec2(min.x + padding.x + size + 8, min.y + padding.y), textColor, label);
        // pop id & 3 colors if they were pushed
        ImGui::PopID();

        if (primary)
        {
            ImGui::PopStyleColor(3);
        }

        // then show tooltip
        tooltip(help);
        return clicked;
    }

    // restyled imgui checkbox
    // changes bg color to purple & checkmark to white
    // then pass bool pointer to imgui
    // imgui toggles & returns if changed
    // restore style colors & attach help
    inline bool checkbox(const char* label, bool* value, const char* help)
    {
        ImGui::PushStyleColor(ImGuiCol_CheckboxSelectedBg, ImVec4(0.43f, 0.32f, 0.73f, 1));
        ImGui::PushStyleColor(ImGuiCol_CheckMark, ImVec4(1, 1, 1, 1));
        const bool changed = ImGui::Checkbox(label, value);
        ImGui::PopStyleColor(2);
        tooltip(help);
        return changed;
    }

    // make xyz color coded
    // 0/1/2 for xyz
    // all three hidden ##value inputs have unique ids
    inline bool xyz(const char* label, float* values, float speed, float minimum = 0, float maximum = 0)
    {
        ImGui::PushID(label);
        ImGui::TextUnformatted(label);
        const char* axes[] = {"X", "Y", "Z"};
        const ImVec4 colors[] = {{0.95f, 0.43f, 0.48f, 1}, {0.43f, 0.82f, 0.57f, 1}, {0.42f, 0.65f, 0.95f, 1}};
        const float width = std::max(28.0f, (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 2) / 3.0f);
        bool changed = false;

        for (int axis = 0; axis < 3; ++axis)
        {
            if (axis)
            {
                ImGui::SameLine();
            }

            ImGui::BeginGroup();
            ImGui::PushID(axis);
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(colors[axis], "%s", axes[axis]);
            ImGui::SetNextItemWidth(width);
            changed |= ImGui::DragFloat("##value", &values[axis], speed, minimum, maximum, "%.3f");
            ImGui::PopID();
            ImGui::EndGroup();
        }

        ImGui::PopID();
        return changed;
    }
}
