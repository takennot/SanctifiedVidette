#include "session_state.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>

// AHAHAHAHAHHAHAHHAHAHAHAAHHAAHHAAHAHHAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
// I am so sorry
namespace
{

    // check if saved settings are ok
    bool validSettings(const GameSettings& settings)
    {
        const auto& render = settings.render;

        return std::isfinite(settings.animationSpeed) && settings.animationSpeed >= 0.0f &&
               std::isfinite(render.fovDegrees) && render.fovDegrees > 0 && render.fovDegrees < 180 &&
               render.faceCullMode >= 0 && render.faceCullMode <= 2 &&
               render.polygonMode >= 0 && render.polygonMode <= 2 &&
               std::isfinite(render.lightDirection.x) && std::isfinite(render.lightDirection.y) &&
               std::isfinite(render.lightDirection.z);
    }

    // validate scene indexes, camera values & editor/playmode consistency
    bool validState(const SessionState& state)
    {
        const auto& editor = state.editor;
        const auto& p = editor.camera.position;
        const auto& o = editor.camera.orientation;

        if (state.levels.empty() || state.levels.size() > 1000 || state.sceneIndex < 0 ||
            static_cast<std::size_t>(state.sceneIndex) >= state.levels.size() || !validSettings(state.settings))
        {
            return false;
        }

        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) ||
            !std::isfinite(o.yaw) || !std::isfinite(o.pitch) || !std::isfinite(o.roll) || std::abs(o.pitch) > 89)
        {
            return false;
        }

        if (editor.active)
        {
            if (editor.previewBackup || editor.previewSceneIndex != -1)
            {
                return false;
            }
        }
        else if (!editor.previewBackup || editor.previewSceneIndex < 0 ||
                 static_cast<std::size_t>(editor.previewSceneIndex) >= state.levels.size())
        {
            return false;
        }

        if (state.liveScene.name != state.levels[state.sceneIndex].name)
        {
            return false;
        }

        if (editor.previewBackup && editor.previewBackup->name != state.levels[editor.previewSceneIndex].name)
        {
            return false;
        }

        return true;
    }

    // write game settings to stream
    void writeSettings(std::ostream& out, const GameSettings& settings)
    {
        const auto& r = settings.render;

        out << r.multiplayer << ' ' << r.textures << ' ' << r.showNormals << ' ' << r.shadows << ' '
            << r.perspective << ' ' << r.cullFaces << ' ' << r.faceCullMode << ' ' << r.polygonMode << ' '
            << r.customLoader << ' ' << r.fovDegrees << ' ' << r.lightDirection.x << ' ' << r.lightDirection.y << ' '
            << r.lightDirection.z << ' ' << settings.gamepadForP2 << ' ' << settings.animate << ' '
            << settings.reverseAnimation << ' ' << settings.animationSpeed << '\n';
    }

    // read game settings from stream
    bool readSettings(std::istream& in, GameSettings& settings)
    {
        auto& r = settings.render;

        return bool(in >> r.multiplayer >> r.textures >> r.showNormals >> r.shadows >> r.perspective >> r.cullFaces
            >> r.faceCullMode >> r.polygonMode >> r.customLoader >> r.fovDegrees >> r.lightDirection.x
            >> r.lightDirection.y >> r.lightDirection.z >> settings.gamepadForP2 >> settings.animate
            >> settings.reverseAnimation >> settings.animationSpeed);
    }

    // just reuse .cyno parser
    bool readScene(std::istream& in, SceneData& scene, std::string& error)
    {
        std::string text;

        if (!(in >> std::quoted(text)))
        {
            return false;
        }

        auto result = parseScene(text);

        if (!result.ok())
        {
            error = result.error;
            return false;
        }

        scene = std::move(result.scene);

        return true;
    }
}

bool saveSession(const SessionState& state, const std::string& path, std::string& error)
{
    if (!validState(state))
    {
        error = "Invalid checkpoint metadata";
        return false;
    }

    auto validScene = [](const SceneData& scene)
        {
            return parseScene(serializeScene(scene)).ok();
        };

    if (!validScene(state.liveScene) || (state.editor.previewBackup && !validScene(*state.editor.previewBackup)))
    {
        error = "Checkpoint contains invalid live or backup scene";
        return false;
    }

    for (const auto& scene : state.levels)
    {
        if (!validScene(scene))
        {
            error = "Checkpoint contains invalid level";
            return false;
        }
    }

    const std::filesystem::path destination(path);
    auto temporary = destination;
    temporary += ".tmp";
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);

    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<float>::max_digits10);
    out << "SV_STATE 1\n" << state.sceneIndex << ' ' << state.levels.size() << '\n';

    const auto& e = state.editor;

    out << e.active << ' ' << e.dirty << ' ' << e.previewSceneIndex << ' ' << e.previewBackup.has_value() << '\n';
    out << e.camera.position.x << ' ' << e.camera.position.y << ' ' << e.camera.position.z << ' '
        << e.camera.orientation.yaw << ' ' << e.camera.orientation.pitch << ' ' << e.camera.orientation.roll << '\n';

    writeSettings(out, state.settings);
    out << std::quoted(serializeScene(state.liveScene)) << '\n';

    if (e.previewBackup)
    {
        out << std::quoted(serializeScene(*e.previewBackup)) << '\n';
    }

    for (const auto& scene : state.levels)
    {
        out << std::quoted(serializeScene(scene)) << '\n';
    }

    out.close();

    if (!out)
    {
        error = "Could not write " + temporary.string();
        return false;
    }

    std::error_code ec;
    std::filesystem::rename(temporary, destination, ec);

    if (ec)
    {
        error = "Could not replace checkpoint: " + ec.message();
        return false;
    }

    error.clear();

    return true;
}

bool loadSession(const std::string& path, SessionState& state, std::string& error)
{
    error.clear();
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);

    if (ec || size > 64 * 1024 * 1024)
    {
        error = "Checkpoint missing or larger than 64 MiB";
        return false;
    }

    std::ifstream in(path, std::ios::binary);
    in.imbue(std::locale::classic());
    std::string magic;
    int version = 0;
    std::size_t count = 0;
    bool hasBackup = false;
    SessionState candidate;
    auto& e = candidate.editor;

    if (!(in >> magic >> version) || magic != "SV_STATE" || version != 1 ||
        !(in >> candidate.sceneIndex >> count) || count == 0 || count > 1000 ||
        !(in >> e.active >> e.dirty >> e.previewSceneIndex >> hasBackup) ||
        !(in >> e.camera.position.x >> e.camera.position.y >> e.camera.position.z >>
          e.camera.orientation.yaw >> e.camera.orientation.pitch >> e.camera.orientation.roll) ||
        !readSettings(in, candidate.settings))
    {
        error = "Invalid checkpoint header";
        return false;
    }

    if (!readScene(in, candidate.liveScene, error))
    {
        if (error.empty())
        {
            error = "Missing live scene";
            return false;
        }
    }

    if (hasBackup)
    {
        e.previewBackup.emplace();

        if (!readScene(in, *e.previewBackup, error))
        {
            if (error.empty())
            {
                error = "Missing editor backup";
                return false;
            }
        }
    }

    candidate.levels.resize(count);

    for (auto& level : candidate.levels)
    {
        if (!readScene(in, level, error))
        {
            if (error.empty())
            {
                error = "Missing level";
                return false;
            }
        }
    }

    in >> std::ws;

    if (!in.eof() || !validState(candidate))
    {
        error = "Invalid checkpoint metadata or trailing data";
        return false;
    }

    state = std::move(candidate);

    return true;
}
