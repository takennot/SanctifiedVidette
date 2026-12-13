#include "asset_cache.hpp"
#include "obj_loaders.hpp"

#include <iostream>
#include <cmath>
#include <algorithm>
#include <unordered_set>

bool AssetCache::add(const std::string& name, const std::string& objPath, const std::string& texturePath, const std::string& mtlPath)
{
    // if assets_ already contains this name, do nothing, return success
    if (assets_.count(name))
    {
        return true;
    }

    // find or create entry in objText_
    // it - entry (first - path, second - content)
    // inserted - if new entry was created
    auto [it, inserted] = objText_.try_emplace(objPath);

    // if new - read file
    if (inserted)
    {
        // second - obj file content
        it->second = readFile(objPath);
        ++diskReads_; // counted per unique obj path
    }
    // just in case
    if (it->second.empty())
    {
        std::cerr << "Could not open or read OBJ: " << objPath << '\n';
        return false;
    }

    ModelAsset asset;
    asset.path = objPath;
    asset.mtlPath = mtlPath;

    if (!buildModel(name, it->second, asset))
    {
        return false;
    }

    asset.texture = loadOrGetTexture(texturePath);
    objWatches_.try_emplace(objPath, objPath);

    if (!mtlPath.empty())
    {
        mtlWatches_.try_emplace(mtlPath, mtlPath);
    }

    assets_.emplace(name, std::move(asset));

    return true;
}

bool AssetCache::buildModel(const std::string& name, const std::string& text, ModelAsset& asset)
{
    // Both loaders parse the same std::string, so no file reopening
    // these get separate MeshData
    const ObjLoadResult own = loadCustomObj(text);

    std::string mtl;

    if (!asset.mtlPath.empty())
    {
        mtl = readFile(asset.mtlPath);
    }

    const ObjLoadResult external = loadTinyObj(text, mtl);

    if (own.ok())
    {
        asset.custom = uploadMesh(own.mesh);
        asset.customValid = asset.custom.vao != 0;
        // 3 indices per triangle so divide by 3 to get index count
        asset.customTriangles = own.mesh.indices.size() / 3;

        if (asset.customValid)
        {
            ++gpuUploads_;
        }
    }
    else
    {
        asset.error += "Custom: " + own.error + "; ";
    }

    if (external.ok())
    {
        asset.external = uploadMesh(external.mesh);
        asset.externalValid = asset.external.vao != 0;
        asset.externalTriangles = external.mesh.indices.size() / 3;
        if (asset.externalValid)
        {
            ++gpuUploads_;
        }
    }
    else
    {
        asset.error += "TinyObj: " + external.error + "; ";
    }

    for (const auto& warning : own.warnings)
    {
        std::cerr << "[Custom " << name << "] " << warning << '\n';
    }

    for (const auto& warning : external.warnings)
    {
        std::cerr << "[TinyObj " << name << "] " << warning << '\n';
    }

    if (!asset.customValid && !asset.externalValid)
    {
        std::cerr << "OBJ failed: " << name << ": " << asset.error << '\n';
        return false;
    }

    // Used to size the player's look direction marker independently of its mesh.
    auto measureRadius = [&](const MeshData& data)
    {
        for (const Vertex& vertex : data.vertices)
        {
            const float distance = std::sqrt(vertex.px * vertex.px +
                                             vertex.py * vertex.py +
                                             vertex.pz * vertex.pz);

            if (std::isfinite(distance))
            {
                asset.radius = std::max(asset.radius, distance);
            }
        }
    };

    if (asset.customValid)
    {
        measureRadius(own.mesh);
    }

    if (asset.externalValid)
    {
        measureRadius(external.mesh);
    }

    return true;
}

const ModelAsset* AssetCache::find(const std::string& name) const
{
    const auto it = assets_.find(name);
    return it == assets_.end() ? nullptr : &it->second;
}

void AssetCache::clear()
{
    for (auto& pair : assets_)
    {
        destroyMesh(pair.second.custom);
        destroyMesh(pair.second.external);
    }

    for (auto& pair : textures_)
    {
        destroyTexture(pair.second);
    }

    assets_.clear();
    objText_.clear();
    objWatches_.clear();
    mtlWatches_.clear();
    textureWatches_.clear();
    textures_.clear();
    diskReads_ = 0;
    gpuUploads_ = 0;
}

gl::GLuint AssetCache::loadOrGetTexture(const std::string& path)
{
    if (path == "none")
    {
        return 0;
    }

    auto found = textures_.find(path);
    if (found != textures_.end())
    {
        return found->second;
    }

    auto texture = loadTexture(path);
    textures_.emplace(path, texture);
    textureWatches_.try_emplace(path, path);

    return texture;
}

gl::GLuint AssetCache::findTexture(const std::string& path) const
{
    auto found = textures_.find(path);
    return found == textures_.end() ? 0 : found->second;
}

// Poll once per interval, not once per entity or draw call.
void AssetCache::pollChanges()
{
    std::unordered_set<std::string> changedObjects, changedMaterials;

    for (auto& [path, watch] : objWatches_)
    {
        if (!watch.changed(path))
        {
            continue;
        }

        changedObjects.insert(path);
        objText_[path] = readFile(path);
        ++diskReads_;
    }

    for (auto& [path, watch] : mtlWatches_)
    {
        if (watch.changed(path))
        {
            changedMaterials.insert(path);
        }
    }

    for (auto& [name, old] : assets_)
    {
        if (!changedObjects.contains(old.path) && !changedMaterials.contains(old.mtlPath))
        {
            continue;
        }

        ModelAsset replacement;

        replacement.path = old.path;
        replacement.mtlPath = old.mtlPath;
        replacement.texture = old.texture;

        // A bad edit must not erase a working loader version.
        const auto& text = objText_.at(old.path);

        if (!text.empty() && buildModel(name, text, replacement) &&
           (!old.customValid || replacement.customValid) && (!old.externalValid || replacement.externalValid))
        {
            destroyMesh(old.custom);
            destroyMesh(old.external);
            old = std::move(replacement);
            reloadStatus_ = "Reloaded OBJ: " + name;
        }
        else
        {
            destroyMesh(replacement.custom);
            destroyMesh(replacement.external);
            reloadStatus_ = "OBJ reload failed (old mesh kept): " + name;
        }

        std::cerr << reloadStatus_ << '\n';
    }

    for (auto& [path, watch] : textureWatches_)
    {
        if (!watch.changed(path))
        {
            continue;
        }

        // Keep GLuint stable: models, floor, icon atlas and thumbnails hold IDs.
        reloadStatus_ = reloadTexture(textures_.at(path), path)
                        ? "Reloaded texture: " + path
                        : "Texture reload failed (old image kept): " + path;

        std::cerr << reloadStatus_ << '\n';
    }
}
