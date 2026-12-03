#include "scene.hpp"

#include <cmath>
#include <cstdlib>
#include <cerrno>
#include <fstream>
#include <sstream>
#include <unordered_set>
#include <utility>
#include <iomanip>
#include <limits>
#include <locale>
#include <filesystem>

namespace
{
    // remove surrounding spaces, tabs, carriage returns (\r) & newlines (\n) from a string
    std::string trim(std::string text)
    {
        // find first character that is not whitespace
        const auto first = text.find_first_not_of(" \t\r\n");

        // if not found, return empty
        if (first == std::string::npos)
        {
            return {};
        }

        // find last useful charcter
        const auto last = text.find_last_not_of(" \t\r\n");

        // keep only part between first and last
        return text.substr(first, last - first + 1);
    }

    // Convert one numeric token strictly: "12xyz", NaN and infinity are invalid.
    // basically same idea as obj number parser
    // extract one word from the line
    // convert it to a float
    // reject empty/non-numeric text, garbage after a number, out of range results, infinity & NaN
    // store the number in the caller's "out" reference on success
    bool readNumber(std::istringstream& stream, float& out)
    {
        std::string token;

        if (!(stream >> token))
        {
            return false;
        }

        char* end = nullptr;
        errno = 0;
        const float value = std::strtof(token.c_str(), &end);

        if (end == token.c_str() || *end != '\0' || errno == ERANGE || !std::isfinite(value))
        {
            return false;
        }

        out = value;
        return true;
    }

    // after reading the "expected" fields, check that nothing unexpected is left
    // if there is no more text, we good
    // if the next word begins with "#", treat it as inline comment, aka we good
    // otherwise reject extra value(s)
    bool finishLine(std::istringstream& stream)
    {
        std::string extra;
        // Inline # comments are allowed, but unexplained extra arguments are errors.
        return !(stream >> extra) || (!extra.empty() && extra[0] == '#');
    }
}

SceneLoadResult parseScene(std::string_view text)
{
    SceneLoadResult result;
    // for getting line by line
    std::istringstream input(std::string{text});
    std::string line;
    std::size_t lineNumber = 0;
    // if empty, we are outside of entity block.
    // if not - inside an entity block
    std::optional<EntityData> current;
    // names is every entity name in this scene
    // fields is keywords already seen in the current block
    std::unordered_set<std::string> names, fields;
    // prevents duplicates & checks if all reqs are done
    bool seenPlayers[2] = {false, false};
    int goals = 0;

    // capture outside local vars by ref & return sceneloadresult by value
    // return fail("bla bla bla") exits the parseScene()
    auto fail = [&](const std::string& why)
    {
        result.error = "Line " + std::to_string(lineNumber) + ": " + why;
        return result;
    };

    // for each line
    while (std::getline(input, line))
    {
        ++lineNumber;
        line = line.substr(0, line.find('#'));
        // read word by word
        std::istringstream stream(line);
        std::string type;

        // ignore empty lines or comment lines
        if (!(stream >> type))
        {
            continue;
        }

        bool valid = true;

        if (!current)
        {
            if (type == "scene" && result.scene.name.empty())
            {
                std::getline(stream, line);
                result.scene.name = trim(line);

                if (result.scene.name.empty())
                {
                    return fail("Missing scene name");
                }
            }
            else if (type == "entity" && !result.scene.name.empty())
            {
                std::getline(stream, line);
                line = trim(line);

                // insert(line).second is a bool - if it was inserted
                // so if it already exists, that returns false and duplicate is rejected
                if (line.empty() || !names.insert(line).second)
                {
                    return fail("Missing or duplicate entity name");
                }

                // construct a new EntityData inside the optional
                current.emplace();
                current->name.value = line;
                fields.clear();
            }
            else
            {
                return fail("Expected scene name or entity name");
            }

            // go to next line
            continue;
        }

        // at this point current 100% has value because of continue above
        // e is ref to entitydata inside it
        auto& entityData = *current;

        if (type == "end")
        {
            if (!finishLine(stream))
            {
                return fail("end keyword must not have any arguments");
            }

            if (!fields.contains("position"))
            {
                return fail("Entity requires a position component");
            }

            // might change in the future actually (like playing tag gamemode)
            if (entityData.player && entityData.goal)
            {
                return fail("An entity cannot be both player and goal");
            }

            // Visual components are independent of gameplay roles.
            if (entityData.player)
            {
                if (!fields.contains("orientation"))
                {
                    return fail("Player needs orientation");
                }

                if (std::abs(entityData.orientation.pitch) > 89)
                {
                    return fail("Player pitch must be within +/-89 degrees");
                }

                if (seenPlayers[entityData.player->index])
                {
                    return fail("Duplicate player index");
                }

                seenPlayers[entityData.player->index] = true;
            }

            if (entityData.goal && ++goals > 1)
            {
                return fail("Duplicate goal");
            }

            result.scene.entities.push_back(std::move(entityData));
            current.reset();
            continue;
        }

        if (!fields.insert(type).second)
        {
            return fail("Duplicate component: " + type);
        }

        bool ok = true;
        if (type == "position")
        {
            ok = readNumber(stream, entityData.position.x) && readNumber(stream, entityData.position.y) && readNumber(stream, entityData.position.z);
        }
        else if (type == "orientation")
        {
            ok = readNumber(stream, entityData.orientation.yaw) && readNumber(stream, entityData.orientation.pitch);

            if (ok)
            {
                stream >> std::ws;

                if (!stream.eof())
                {
                    ok = readNumber(stream, entityData.orientation.roll);
                }
            }
        }
        else if (type == "scale")
        {
            ok = readNumber(stream, entityData.scale.x);

            entityData.scale.y = entityData.scale.x;
            entityData.scale.z = entityData.scale.x;

            if (ok)
            {
                stream >> std::ws;

                if (!stream.eof())
                {
                    ok = readNumber(stream, entityData.scale.y) && readNumber(stream, entityData.scale.z);
                }
            }

            ok = ok && entityData.scale.x > 0 && entityData.scale.y > 0 && entityData.scale.z > 0;
        }
        else if (type == "mesh")
        {
            entityData.mesh.emplace();
            ok = bool(stream >> entityData.mesh->model);
        }
        else if (type == "texture")
        {
            entityData.texture.emplace();
            ok = bool(stream >> entityData.texture->path);
        }
        else if (type == "rotation")
        {
            entityData.rotation.emplace();
            ok = readNumber(stream, entityData.rotation->degreesPerSecond);
        }
        else if (type == "player")
        {
            std::string id;
            ok = bool(stream >> id) && (id == "1" || id == "2");
            if (ok)
            {
                entityData.player = Player{id == "1" ? 0 : 1};
            }
        }
        else if (type == "goal")
        {
            entityData.goal = true;
        }
        else
        {
            return fail("Unknown component: " + type);
        }

        if (!ok || !finishLine(stream))
        {
            return fail("Invalid component: " + type);
        }
    }

    if (current)
    {
        return fail("Missing end for entity " + current->name.value);
    }

    if (result.scene.name.empty() || !seenPlayers[0] || !seenPlayers[1] || goals != 1)
    {
        return fail("Scene needs a name, both players, one goal");
    }

    return result;
}

SceneLoadResult loadScene(const std::string& path)
{
    // try open file at path
    std::ifstream file(path);

    // return error if fail
    if (!file)
    {
        SceneLoadResult result;
        result.error = "Cannot open scene file: " + path;
        return result;
    }

    // read whole file into contents
    std::ostringstream contents;
    contents << file.rdbuf();
    // structure the data
    SceneLoadResult result = parseScene(contents.str());

    // if parsing fails, prefix error with file path so we know which scenes did that
    if (!result.ok())
    {
        result.error = path + ": " + result.error;
    }

    return result;
}

bool SceneCollection::load(const std::vector<std::string>& paths, std::string& error)
{
    std::vector<SceneData> next;
    std::unordered_set<std::string> names;

    // for each provided path, call loadScene
    for (const auto& path : paths)
    {
        auto result = loadScene(path);

        // if file fails, store the error, clear loaded scenes & return false
        if (!result.ok())
        {
            error = result.error;
            return false;
        }

        // check & reject duplicates
        if (!names.insert(result.scene.name).second)
        {
            error = "Duplicate scene name: " + result.scene.name;
            return false;
        }

        // if scene is okay, move it to scenes_
        next.push_back(std::move(result.scene));
    }

    // at least 3 scenes innit
    if (next.size() < 3)
    {
        error = "At least three scene files are required";
        return false;
    }

    // loaded all successfully
    scenes_ = std::move(next);
    paths_ = paths;
    error.clear();
    return true;
}

// parser but inverted lol
std::string serializeScene(const SceneData& scene)
{
    // builds text in memory
    std::ostringstream output;
    // stable formatting like with . and ,
    output.imbue(std::locale::classic());
    // floats should have max 10 digits because why do you need more
    output << std::setprecision(std::numeric_limits<float>::max_digits10);
    output << "# Sanctified Vidette scene\nscene " << scene.name << "\n\n";

    for (const EntityData& entity : scene.entities)
    {
        output << "entity " << entity.name.value << '\n';
        output << "  position " << entity.position.x << ' ' << entity.position.y << ' ' << entity.position.z << '\n';
        output << "  orientation " << entity.orientation.yaw << ' ' << entity.orientation.pitch << ' ' << entity.orientation.roll << '\n';
        output << "  scale " << entity.scale.x << ' ' << entity.scale.y << ' ' << entity.scale.z << '\n';

        if (entity.player)
        {
            output << "  player " << entity.player->index + 1 << '\n';
        }

        if (entity.goal)
        {
            output << "  goal\n";
        }

        if (entity.mesh)
        {
            output << "  mesh " << entity.mesh->model << '\n';
        }

        if (entity.texture)
        {
            output << "  texture " << entity.texture->path << '\n';
        }

        if (entity.rotation)
        {
            output << "  rotation " << entity.rotation->degreesPerSecond << '\n';
        }

        output << "end\n\n";
    }

    return output.str();
}

bool saveScene(const SceneData& scene, const std::string& path, std::string& error)
{
    const std::string text = serializeScene(scene);
    const auto validated = parseScene(text);

    if (!validated.ok())
    {
        error = validated.error;
        return false;
    }

    // Write a temporary file first so a failed write cannot truncate the original.
    const std::filesystem::path destination(path);
    auto temporary = destination;
    temporary += ".tmp";
    std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
    file << text;
    file.close();

    if (!file)
    {
        error = "Could not write " + temporary.string();
        return false;
    }

    std::error_code ec;
    std::filesystem::rename(temporary, destination, ec);

    if (ec)
    {
        error = "Could not replace " + path + ": " + ec.message();
        return false;
    }

    error.clear();
    return true;
}
