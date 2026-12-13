#include "level_editor.hpp"
#include "transform.hpp"
#include "editor_widgets.hpp"
#include "viewport_coordinates.hpp"
#include <imgui.h>
#include <ImGuizmo.h>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <unordered_set>
#include <cctype>

namespace
{
    // displays current model key, opens a combo listing assets.items(), copies selected name into passed string ref
    // returns true when item is selected.
    bool meshCombo(const char* label, std::string& model, const AssetCache& assets)
    {
        bool changed = false;

        if (ImGui::BeginCombo(label, model.c_str()))
        {
            for (const auto& [name, asset] : assets.items())
            {
                if (ImGui::Selectable(name.c_str(), model == name))
                {
                    model = name;
                    changed = true;
                }
            }

            ImGui::EndCombo();
        }

        return changed;
    }

    // check if finite (oh really?)
    bool finite3(const float* values)
    {
        return std::isfinite(values[0]) && std::isfinite(values[1]) && std::isfinite(values[2]);
    }

    // convert strings to lowercase & find to check substring
    // empty filter matches all
    // copies allocate strings on each call, not very good
    // TODO: optimize it for large lists
    bool matchesFilter(const std::string& name, const char* filter)
    {
        auto lower = [](std::string text)
        {
            for (char& c : text)
            {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }

            return text;
        };

        return lower(name).find(lower(filter)) != std::string::npos;
    }
}

// clear selection, dirty & gizmo state
// because new activated scene has new entity ids
// reset playtest backup
// start from p1 camera pose + offset
// refresh texture paths
// this is called after intitial activation, edit mode scene changes & successful reload
EditorSession LevelEditor::captureSession() const
{
    return {active_, dirty_, camera_, previewBackup_, previewSceneIndex_};
}

void LevelEditor::restoreSession(const EditorSession& state)
{
    active_ = state.active;
    dirty_ = state.dirty;
    camera_ = state.camera;
    previewBackup_ = state.previewBackup;
    previewSceneIndex_ = state.previewSceneIndex;
    // restoring a scene creates new entity IDs
    selected_ = 0;
    gizmoUsing_ = false;
    status_ = "Session restored";
    refreshTextures();
}

void LevelEditor::sceneChanged(const GameWorld& ecs)
{
    selected_ = 0;
    dirty_ = false;
    gizmoUsing_ = false;
    previewBackup_.reset();
    previewSceneIndex_ = -1;
    camera_ = ecs.camera(0);
    const glm::vec3 position = asVec3(camera_.position) - forward(camera_.orientation) * 5.0f + glm::vec3(0, 2, 0);
    camera_.position = {position.x, position.y, position.z};
    camera_.orientation.pitch = std::max(-89.0f, camera_.orientation.pitch - 8.0f);
    refreshTextures();
}

// entering play - capture current ecs into scenedata, record scene index, set active false, clear selection & drag state
// return to edit - set active true, restore original scene index, activate backup (in case if there are destroyed / created entities), clear backup & selection.
void LevelEditor::toggle(GameWorld& ecs, const SceneCollection& scenes, int& sceneIndex)
{
    if (active_)
    {
        // Play mode may move through several levels. Keep the original editing snapshot.
        previewBackup_ = ecs.snapshot(scenes.at(sceneIndex).name);
        previewSceneIndex_ = sceneIndex;
        active_ = false;
        selected_ = 0;
        gizmoUsing_ = false;

        return;
    }

    active_ = true;

    if (previewBackup_)
    {
        sceneIndex = previewSceneIndex_;
        ecs.activate(*previewBackup_);
        previewBackup_.reset();
        previewSceneIndex_ = -1;
    }
    else
    {
        ecs.activate(scenes.at(sceneIndex));
        sceneChanged(ecs);
    }

    selected_ = 0;
    gizmoUsing_ = false;
    status_ = "Edit mode. Gameplay is paused.";
}

const SceneData& LevelEditor::playScene(const SceneCollection& scenes, int index) const
{
    if (previewBackup_ && index == previewSceneIndex_)
    {
        return *previewBackup_;
    }

    return scenes.at(index);
}

void LevelEditor::moveCamera(const PlayerCommand& command, float dt)
{
    if (!gizmoUsing_)
    {
        updatePlayer(camera_.position, camera_.orientation, command, dt);
    }
}

// start with deafult & none
// go through all textures
void LevelEditor::refreshTextures()
{
    texturePaths_ = {"default", "none"};
    std::error_code error;
    std::filesystem::recursive_directory_iterator iterator("assets/textures", error), end;

    while (!error && iterator != end)
    {
        if (iterator->is_regular_file(error))
        {
            auto extension = iterator->path().extension().string();

            for (char& c : extension)
            {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }

            const auto path = iterator->path().generic_string();

            if ((extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".bmp" || extension == ".tga") &&
                path.find_first_of(" \t\r\n#") == std::string::npos)
            {
                texturePaths_.push_back(path);
            }
        }

        iterator.increment(error);
    }

    std::sort(texturePaths_.begin() + 2, texturePaths_.end());
}

// check if mesh exists in cache, build entitydata with mesh & texture
// spawn pos is camera pos plus norm forward * 6
// snapshot scene to collect existing names & find usable scale from first entity using that mesh
// otherwise use special defaults for teapot & fishclown (because teapot is fucking huge, and fish is size of a molecule)
// name it old name + 1
// ecs.spawn(data) creates entity & returns selected id
// mark dirty, set status
// TODO: optimize for bigger editor
void LevelEditor::spawnObject(GameWorld& ecs, const AssetCache& assets)
{
    if (!assets.find(spawnMesh_))
    {
        status_ = "Choose a registered mesh first.";
        return;
    }

    EntityData data;
    data.mesh = Mesh{spawnMesh_};
    data.texture = Texture{};
    const glm::vec3 position = asVec3(camera_.position) + forward(camera_.orientation) * 6.0f;
    data.position = {position.x, position.y, position.z};

    // Reuse the scale of an existing instance of this mesh where possible.
    const auto snapshot = ecs.snapshot("Editor");
    std::unordered_set<std::string> names;
    bool foundScale = false;

    for (const auto& entity : snapshot.entities)
    {
        names.insert(entity.name.value);

        if (!foundScale && entity.mesh && entity.mesh->model == spawnMesh_)
        {
            data.scale = entity.scale;
            foundScale = true;
        }
    }

    // MAN THIS TEAPOT IS HUGE
    if (!foundScale && spawnMesh_ == "teapot")
    {
        data.scale = {0.02f, 0.02f, 0.02f};
    }

    // MAN THIS FISH IS SMALL
    if (!foundScale && spawnMesh_ == "fishclown")
    {
        data.scale = {9.0f, 9.0f, 9.0f};
    }

    int suffix = 1;

    do
    {
        data.name.value = spawnMesh_ + "_" + std::to_string(suffix++);
    }
    while (names.contains(data.name.value));

    selected_ = ecs.spawn(data);
    dirty_ = true;
    status_ = "Spawned " + data.name.value;
}

// return if no selection
// delete with ecs.erase
// gameworld handles if mandatory obj
void LevelEditor::deleteSelected(GameWorld& ecs)
{
    if (!selected_)
    {
        return;
    }

    if (ecs.erase(selected_))
    {
        selected_ = 0;
        dirty_ = true;
        status_ = "Entity deleted.";
    }
    else
    {
        status_ = "Players and the goal are required by the scene format.";
    }
}

// get scene slot, snapshot using scene title, call saveScene with stored path
// if fail, keep dirty & original in memory collection
// if ok, move snapshot into collection slot, clear dirty
void LevelEditor::save(GameWorld& ecs, SceneCollection& scenes, int index)
{
    const auto slot = static_cast<std::size_t>(index);
    auto snapshot = ecs.snapshot(scenes.at(slot).name);
    std::string error;

    if (!saveScene(snapshot, scenes.path(slot), error))
    {
        status_ = "Save failed: " + error;
        return;
    }

    scenes.replace(slot, std::move(snapshot));
    dirty_ = false;
    status_ = "Saved " + scenes.path(slot);
}

// read current scenes source file, check bunch of stuff if ok
// if all ok, activate parsed scene, replace collection slot, call sceneChanged & report ok
void LevelEditor::reload(GameWorld& ecs, AssetCache& assets, SceneCollection& scenes, int index)
{
    const auto slot = static_cast<std::size_t>(index);
    auto result = loadScene(scenes.path(slot));

    if (!result.ok())
    {
        status_ = "Reload failed: " + result.error;
        return;
    }

    for (std::size_t other = 0; other < scenes.count(); ++other)
    {
        if (other != slot && scenes.at(other).name == result.scene.name)
        {
            status_ = "Reload failed: duplicate scene name.";
            return;
        }
    }

    for (const auto& entity : result.scene.entities)
    {
        if (entity.mesh && !assets.find(entity.mesh->model))
        {
            status_ = "Reload failed: unknown mesh " + entity.mesh->model;
            return;
        }
    }

    for (const auto& entity : result.scene.entities)
    {
        if (entity.texture && entity.texture->path != "default" && entity.texture->path != "none")
        {
            assets.loadOrGetTexture(entity.texture->path);
        }
    }

    ecs.activate(result.scene);
    scenes.replace(slot, std::move(result.scene));
    sceneChanged(ecs);
    status_ = "Reloaded " + scenes.path(slot);
}

// this shit IS LONG YOOOOOOOOOOOOOOOOOOOO
int LevelEditor::drawPanel(GameWorld& ecs, AssetCache& assets, SceneCollection& scenes, int sceneIndex)
{
    int nextScene = -1;

    if (ImGui::Begin("Level Editor"))
    {
        ImGui::TextUnformatted("EDIT MODE | F5: Play / Edit");
        ImGui::TextUnformatted("WASD / Space / Ctrl | RMB: Look");
        ImGui::Text("%s%s", scenes.at(sceneIndex).name.c_str(), dirty_ ? " *" : "");

        if (ImGui::BeginCombo("Scene", scenes.at(sceneIndex).name.c_str()))
        {
            for (std::size_t i = 0; i < scenes.count(); ++i)
            {
                if (ImGui::Selectable(scenes.at(i).name.c_str(), static_cast<int>(i) == sceneIndex))
                {
                    nextScene = static_cast<int>(i);
                }
            }

            ImGui::EndCombo();
        }

        if (EditorWidgets::button("Save", EditorWidgets::Icon::Save, "Write the edited scene to disk (Ctrl+S)."))
        {
            save(ecs, scenes, sceneIndex);
        }

        ImGui::SameLine();

        if (ImGui::Button("Reload from disk"))
        {
            if (dirty_)
            {
                ImGui::OpenPopup("Discard edits?");
            }
            else
            {
                reload(ecs, assets, scenes, sceneIndex);
            }
        }

        if (ImGui::BeginPopupModal("Discard edits?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted("Discard unsaved changes and reload the scene file?");

            if (ImGui::Button("Reload"))
            {
                reload(ecs, assets, scenes, sceneIndex);
                ImGui::CloseCurrentPopup();
            }

            ImGui::SameLine();

            if (ImGui::Button("Cancel"))
            {
                ImGui::CloseCurrentPopup();
            }

            ImGui::EndPopup();
        }

        ImGui::TextWrapped("%s", status_.c_str());
        ImGui::Separator();
        meshCombo("Spawn mesh", spawnMesh_, assets);

        // Poorple
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.50f, 0.41f, 0.83f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.59f, 0.51f, 0.90f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.43f, 0.35f, 0.75f, 1.0f));

        if (EditorWidgets::button("Spawn object", EditorWidgets::Icon::Plus, "Create an entity in front of the editor camera.", true))
        {
            spawnObject(ecs, assets);
        }

        ImGui::PopStyleColor(3);

        ImGui::Separator();
        ImGui::Text("Hierarchy (%zu)", ecs.entityCount());
        ImGui::InputText("Filter", filter_, sizeof(filter_));

        if (ImGui::BeginChild("Entities", ImVec2(0, 0), true))
        {
            // for each scene entity, read snapshot, check name filter
            // clicking updates selected_
            // draw icon & text, goal/player have own icons, other box
            // The list reads data copies each frame. A dedicated Name/role query would be cheaper for large scenes
            for (auto entity : ecs.entities())
            {
                EntityData data;

                if (!ecs.readEntity(entity.id(), data) || !matchesFilter(data.name.value, filter_))
                {
                    continue;
                }

                const std::string label = "##entity" + std::to_string(entity.id());
                const float rowHeight = ImGui::GetTextLineHeight();

                if (ImGui::Selectable(label.c_str(), selected_ == entity.id(), 0, ImVec2(0, rowHeight)))
                {
                    selected_ = entity.id();
                }

                auto icon = EditorWidgets::Icon::Box;

                if (data.player)
                {
                    icon = EditorWidgets::Icon::User;
                }
                else if (data.goal)
                {
                    icon = EditorWidgets::Icon::Target;
                }

                const ImVec2 min = ImGui::GetItemRectMin();
                const ImVec2 rowStart(min.x + 5, min.y + ImGui::GetStyle().ItemSpacing.y * 0.5f);

                EditorWidgets::drawIcon(ImGui::GetWindowDrawList(), icon, rowStart, rowHeight, ImGui::GetColorU32(ImGuiCol_TextDisabled));
                ImGui::GetWindowDrawList()->AddText(ImVec2(rowStart.x + rowHeight + 8, rowStart.y), ImGui::GetColorU32(ImGuiCol_Text), data.name.value.c_str());
            }
        }

        ImGui::EndChild();
    }

    ImGui::End();

    // read selected entity into local EntityData
    // if selcted 0 or invalid, clear it and show selection instructions
    if (ImGui::Begin("Inspector"))
    {
        EntityData data;

        if (selected_ && ecs.readEntity(selected_, data))
        {
            ImGui::Text("Inspector: %s", data.name.value.c_str());

            if (ImGui::Button("Focus camera on entity"))
            {
                const glm::vec3 focus = asVec3(data.position) - forward(camera_.orientation) * 8.0f;
                camera_.position = {focus.x, focus.y, focus.z};
            }

            bool changed = false;
            using namespace EditorWidgets;
            ImGui::PushID(static_cast<int>(selected_ & 0xFFFFFFFFu));

            if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen))
            {
                float position[3] = {data.position.x, data.position.y, data.position.z};

                if (xyz("Position", position, 0.05f) && finite3(position))
                {
                    data.position = {position[0], position[1], position[2]};
                    changed = true;
                }

                float angles[3] = {data.orientation.pitch, data.orientation.yaw, data.orientation.roll};

                if (xyz("Rotation (degrees)", angles, 1.0f) && finite3(angles))
                {
                    data.orientation = {angles[1], data.player ? std::clamp(angles[0], -89.0f, 89.0f) : angles[0], angles[2]};
                    changed = true;
                }

                if (data.player)
                {
                    ImGui::TextDisabled("Player roll affects the mesh, not the camera.");
                }

                float scale[3] = {data.scale.x, data.scale.y, data.scale.z};

                if (xyz("Scale", scale, 0.01f, 0.0001f, 10000.0f) && finite3(scale))
                {
                    data.scale = {std::max(scale[0], 0.0001f), std::max(scale[1], 0.0001f), std::max(scale[2], 0.0001f)};
                    changed = true;
                }
            }

            // show player number or goal radius and show that its mandatory
            // mesh section exists only when data.mesh
            // meshCombo changes its model key
            // data.mesh.reset() removes it
            // for texture - choose path from list, preload into assetcache
            if (data.player || data.goal)
            {
                if (ImGui::CollapsingHeader("Gameplay role", ImGuiTreeNodeFlags_DefaultOpen))
                {
                    if (data.player)
                    {
                        ImGui::Text("Player %d", data.player->index + 1);
                    }
                    else
                    {
                        ImGui::TextUnformatted("Goal - reach within 2 world units");
                    }

                    ImGui::TextDisabled("Required role; visuals are editable.");
                }
            }

            if (data.mesh && ImGui::CollapsingHeader("Mesh", ImGuiTreeNodeFlags_DefaultOpen))
            {
                changed |= meshCombo("Model", data.mesh->model, assets);

                if (button("Remove mesh", Icon::Minus, "Remove the Mesh component. Roles retain their fallback visuals."))
                {
                    data.mesh.reset();
                    changed = true;
                }
            }

            if (data.texture && ImGui::CollapsingHeader("Texture", ImGuiTreeNodeFlags_DefaultOpen))
            {
                if (ImGui::BeginCombo("Image", data.texture->path.c_str()))
                {
                    for (const auto& path : texturePaths_)
                    {
                        if (ImGui::Selectable(path.c_str(), path == data.texture->path))
                        {
                            if (path != "default" && path != "none")
                            {
                                assets.loadOrGetTexture(path);
                            }

                            data.texture->path = path;
                            changed = true;
                        }
                    }

                    ImGui::EndCombo();
                }

                gl::GLuint texture = 0;

                if (data.texture->path == "default" && data.mesh)
                {
                    if (const auto* model = assets.find(data.mesh->model))
                    {
                        texture = model->texture;
                    }
                }
                else if (data.texture->path != "none")
                {
                    texture = assets.findTexture(data.texture->path);
                }

                if (texture)
                {
                    ImGui::Image(static_cast<ImTextureID>(texture), ImVec2(80, 80), ImVec2(0,1), ImVec2(1,0));
                }

                if (button("Remove texture", Icon::Minus, "Remove Texture; the mesh will use its registered default."))
                {
                    data.texture.reset();
                    changed = true;
                }
            }

            // auto rotation exists only when compoinent
            if (data.rotation && ImGui::CollapsingHeader("Auto rotation", ImGuiTreeNodeFlags_DefaultOpen))
            {
                float speed = data.rotation->degreesPerSecond;

                if (ImGui::DragFloat("Degrees/sec", &speed, 1.0f) && std::isfinite(speed))
                {
                    data.rotation->degreesPerSecond = speed;
                    changed = true;
                }

                if (button("Remove rotation", Icon::Minus, "Remove Rotation so the entity stops auto-rotating in play mode."))
                {
                    data.rotation.reset();
                    changed = true;
                }
            }

            // TODO: add automatic reflection over every Flecs component type
            // rn its hardcoded af
            // for now update descriptor, parser, serializer, ecs & inspector to add new component
            if (button("Add component", Icon::Plus, "Attach an optional component to this live Flecs entity.", true))
            {
                ImGui::OpenPopup("Components");
            }

            if (ImGui::BeginPopup("Components"))
            {
                if (!data.mesh && ImGui::MenuItem("Mesh", nullptr, false, !assets.items().empty()))
                {
                    data.mesh = Mesh{assets.items().begin()->first};
                    changed = true;
                }

                if (!data.texture && ImGui::MenuItem("Texture"))
                {
                    data.texture = Texture{};
                    changed = true;
                }

                if (!data.rotation && ImGui::MenuItem("Rotation"))
                {
                    data.rotation = Rotation{30.0f};
                    changed = true;
                }

                if (data.mesh && data.texture && data.rotation)
                {
                    ImGui::TextDisabled("All optional components attached.");
                }

                ImGui::EndPopup();
            }

            if (changed && ecs.editEntity(selected_, data))
            {
                dirty_ = true;
            }

            ImGui::Separator();

            if (!data.player && !data.goal)
            {
                if (button("Delete entity", Icon::Trash, "Delete this entity (Del)."))
                {
                    deleteSelected(ecs);
                }

                if (!data.mesh)
                {
                    ImGui::TextDisabled("No mesh: select via hierarchy.");
                }
            }

            ImGui::PopID();
        }
        else
        {
            selected_ = 0;
            ImGui::TextUnformatted("Select an entity in the hierarchy or scene.");
        }

        ImGui::Separator();
        ImGui::TextUnformatted("Gizmo (1 / 2 / 3)");

        if (ImGui::RadioButton("Move", tool_ == Tool::Move))
        {
            tool_ = Tool::Move;
        }

        ImGui::SameLine();

        if (ImGui::RadioButton("Rotate", tool_ == Tool::Rotate))
        {
            tool_ = Tool::Rotate;
        }

        ImGui::SameLine();

        if (ImGui::RadioButton("Scale", tool_ == Tool::Scale))
        {
            tool_ = Tool::Scale;
        }

        EditorWidgets::checkbox("Local axes", &localAxes_, "Use the selected entity's local axes instead of world axes.");
        ImGui::SameLine();
        EditorWidgets::checkbox("Snap", &snapping_, "Snap to position, rotation and scale increments.");
    }

    ImGui::End();
    return nextScene;
}

// IFIFIFIFIFIFIFIFIFIFIF
void LevelEditor::handleShortcuts(GameWorld& ecs, SceneCollection& scenes, int sceneIndex, bool viewportFocused)
{
    const ImGuiIO& io = ImGui::GetIO();

    if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
    {
        return;
    }

    if (io.WantTextInput || ImGui::IsAnyItemActive() || gizmoUsing_)
    {
        return;
    }

    if (viewportFocused)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_Delete, false))
        {
            deleteSelected(ecs);
        }

        if (ImGui::IsKeyPressed(ImGuiKey_1, false))
        {
            tool_ = Tool::Move;
        }

        if (ImGui::IsKeyPressed(ImGuiKey_2, false))
        {
            tool_ = Tool::Rotate;
        }

        if (ImGui::IsKeyPressed(ImGuiKey_3, false))
        {
            tool_ = Tool::Scale;
        }
    }

    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false))
    {
        save(ecs, scenes, sceneIndex);
    }
}

// prepare imguizmo (and my sanity)
// gets editor camera, id, renderer, current options, img rect, fb dims
// if scene invalid, clear drag state, reutnr
// blocked blocks new interactions when mouse no over img, popup open, or when RMB
// drawing clip rect is scene img
// save last frame drag status "wasUsing" & reset current status
// read selected entity.
// choose operation from tool
// build same model matrix that renderer uses (entityModelMatrix)
// build editor view matrix & projection
// select scene viewports draw list
// scale is always local
// world x is global x axis, local x is model
void LevelEditor::interactViewport(GameWorld& ecs, Renderer& renderer, const AssetCache& assets,
                                   const RenderOptions& options, const SceneViewport& viewport, int width, int height)
{
    const ImGuiIO& io = ImGui::GetIO();

    if (!viewport.visible || width <= 0 || height <= 0)
    {
        gizmoUsing_ = false;
        return;
    }

    const bool popupOpen = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    const bool blocked = !viewport.hovered || popupOpen || ImGui::IsMouseDown(ImGuiMouseButton_Right);

    ImDrawList* drawList = ImGui::GetWindowDrawList();

    const ImVec2 end(viewport.origin.x + viewport.size.x, viewport.origin.y + viewport.size.y);

    drawList->PushClipRect(viewport.origin, end, true);

    bool gizmoOver = false;
    const bool wasUsing = gizmoUsing_;
    gizmoUsing_ = false;
    EntityData data;

    if (selected_ && ecs.readEntity(selected_, data))
    {
        auto operation = ImGuizmo::TRANSLATE;

        if (tool_ == Tool::Rotate)
        {
            operation = ImGuizmo::ROTATE;
        }

        if (tool_ == Tool::Scale)
        {
            operation = ImGuizmo::SCALE;
        }

        // Use the same model transform for rendering, picking and gizmos.
        glm::mat4 model = entityModelMatrix(data.position, data.orientation, data.scale, data.player.has_value());
        const glm::mat4 view = viewMatrix(camera_);
        const glm::mat4 projection = Renderer::projectionMatrix(width, height, options);

        ImGuizmo::SetOrthographic(!options.perspective);
        ImGuizmo::SetDrawlist(drawList);
        ImGuizmo::SetRect(viewport.origin.x, viewport.origin.y, viewport.size.x, viewport.size.y);

        // UI hover blocks new manipulations. An active drag can finish normally.
        ImGuizmo::Enable(!popupOpen && (!blocked || wasUsing));
        float snap[3] = {0.5f, 0.5f, 0.5f};
        if (operation == ImGuizmo::ROTATE)
        {
            snap[0] = 15.0f;
        }

        if (operation == ImGuizmo::SCALE)
        {
            snap[0] = snap[1] = snap[2] = 0.1f;
        }

        const auto mode = operation == ImGuizmo::SCALE || localAxes_ ? ImGuizmo::LOCAL : ImGuizmo::WORLD;

        if (ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(projection), operation, mode,
                                 glm::value_ptr(model), nullptr, snapping_ ? snap : nullptr))
        {
            float translation[3], angles[3], scale[3];
            ImGuizmo::DecomposeMatrixToComponents(glm::value_ptr(model), translation, angles, scale);

            if (finite3(translation) && finite3(angles) && finite3(scale))
            {
                if (operation == ImGuizmo::TRANSLATE)
                {
                    data.position = {translation[0], translation[1], translation[2]};
                }

                if (operation == ImGuizmo::ROTATE)
                {
                    if (data.player)
                    {
                        data.orientation = playerOrientationFromMatrix(model, data.orientation);
                    }
                    else
                    {
                        data.orientation = {angles[1], angles[0], angles[2]};
                    }
                }

                if (operation == ImGuizmo::SCALE)
                {
                    data.scale = {std::max(scale[0], 0.0001f), std::max(scale[1], 0.0001f), std::max(scale[2], 0.0001f)};
                }

                if (ecs.editEntity(selected_, data))
                {
                    dirty_ = true;
                }
            }
        }

        gizmoUsing_ = ImGuizmo::IsUsing();
        gizmoOver = ImGuizmo::IsOver();
    }

    // to avoid selecting obj behind gizmo arrow
    drawList->PopClipRect();

    if (!blocked && !wasUsing && !gizmoUsing_ && !gizmoOver && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        // ImGui mouse coordinates use top left logical pixels. OpenGL uses bottom left framebuffer pixels.
        const auto pixel = viewportPixel(io.MousePos.x, io.MousePos.y, viewport.origin.x, viewport.origin.y, viewport.size.x, viewport.size.y, width, height);

        if (pixel)
        {
            selected_ = renderer.pick(pixel->x, pixel->y, width, height, camera_, ecs, assets, options);
        }
    }
}

// TODO: rewrite later into an actually good asset browser
// a little dogshit, but good enough for now
// plus duplicates spawn logic because yeah why not, might as well
// create separate dockable window
// refresh rescans texture dir
void LevelEditor::drawAssetBrowser(GameWorld& ecs, AssetCache& assets)
{
    using namespace EditorWidgets;

    if (ImGui::Begin("Asset Browser"))
    {
        if (ImGui::Button("Refresh"))
        {
            refreshTextures();
        }

        ImGui::SameLine();
        ImGui::SetNextItemWidth(180.0f);
        ImGui::InputTextWithHint("##assetfilter", "Search assets...", assetFilter_, sizeof(assetFilter_));

        EntityData selectedData;
        const bool hasSelection = selected_ && ecs.readEntity(selected_, selectedData);

        if (hasSelection)
        {
            ImGui::TextDisabled("Selected entity: %s", selectedData.name.value.c_str());
        }
        else
        {
            ImGui::TextDisabled("Select an entity to assign assets, or choose a mesh and use Spawn.");
        }

        if (ImGui::BeginTabBar("Asset types"))
        {
            if (ImGui::BeginTabItem("Meshes"))
            {
                ImGui::Text("Selected mesh: %s", spawnMesh_.c_str());

                if (button("Spawn selected mesh", Icon::Plus, "Spawn the chosen mesh in front of the camera.", true))
                {
                    spawnObject(ecs, assets);
                }

                ImGui::SameLine();
                ImGui::BeginDisabled(!hasSelection || !assets.find(spawnMesh_));

                if (button("Assign mesh", Icon::Box, "Attach or replace Mesh on the selected entity."))
                {
                    selectedData.mesh = Mesh{spawnMesh_};

                    if (ecs.editEntity(selected_, selectedData))
                    {
                        dirty_ = true;
                    }
                }

                ImGui::EndDisabled();

                for (const auto& [name, asset] : assets.items())
                {
                    if (!matchesFilter(name, assetFilter_))
                    {
                        continue;
                    }

                    ImGui::PushID(name.c_str());

                    if (ImGui::Selectable(name.c_str(), spawnMesh_ == name, 0, ImVec2(140.0f, 0)))
                    {
                        spawnMesh_ = name;
                    }

                    tooltip(asset.path.c_str());
                    ImGui::SameLine();
                    ImGui::TextDisabled("%zu triangles", asset.externalTriangles);
                    ImGui::PopID();
                }

                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Textures"))
            {
                ImGui::TextDisabled("Click a texture thumbnail to attach it to the selected entity.");

                // Texture objects are cached
                const float tileWidth = 112.0f;
                const int columns = std::max(1, static_cast<int>(ImGui::GetContentRegionAvail().x / (tileWidth + ImGui::GetStyle().ItemSpacing.x)));
                int tile = 0;

                for (const auto& path : texturePaths_)
                {
                    if (path == "default" || path == "none" || !matchesFilter(path, assetFilter_))
                    {
                        continue;
                    }

                    if (tile++ % columns != 0)
                    {
                        ImGui::SameLine();
                    }

                    ImGui::PushID(path.c_str());
                    ImGui::BeginGroup();

                    const gl::GLuint texture = assets.loadOrGetTexture(path);

                    if (texture && ImGui::ImageButton("##thumbnail", static_cast<ImTextureID>(texture), ImVec2(88, 88), ImVec2(0,1), ImVec2(1,0)))
                    {
                        if (hasSelection)
                        {
                            selectedData.texture = Texture{path};

                            if (ecs.editEntity(selected_, selectedData))
                            {
                                dirty_ = true;
                            }
                        }
                    }

                    tooltip(path.c_str());
                    const auto filename = std::filesystem::path(path).filename().string();

                    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + tileWidth);
                    ImGui::TextUnformatted(filename.c_str());
                    ImGui::PopTextWrapPos();
                    ImGui::EndGroup();
                    ImGui::PopID();
                }

                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }
    }

    ImGui::End();
}
