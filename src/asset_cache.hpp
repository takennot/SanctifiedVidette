#pragma once

#include "gpu.hpp"
#include "file_watch.hpp"
#include <map>
#include <string>
#include <unordered_map>

// reloading .obj top to bottom
// cat.obj modified
// read obj file once, store contents in objText_
// custom/tiny loader
// create replacement gpu meshes
// replace cached model if valid, otherwise keep previous model

// represents one model name registered in the scene
// 2 versions + 1 texture
struct ModelAsset
{
    GPU_Mesh custom;
    GPU_Mesh external;
    gl::GLuint texture = 0;
    std::string path;
    std::string mtlPath;
    std::string error;
    // maximum local vertex distance from model origin
    float radius = 0.0f;
    // for imgui
    std::size_t customTriangles = 0;
    std::size_t externalTriangles = 0;
    bool customValid = false;
    bool externalValid = false;
};

// All meshes and png textures get uploaded once on registration
// this class owns all named models & obj text strings
class AssetCache
{
    public:
        // register one model, name is lookup key
        bool add(const std::string& name, const std::string& objPath, const std::string& texturePath, const std::string& mtlPath = "");

        gl::GLuint loadOrGetTexture(const std::string& path);

        gl::GLuint findTexture(const std::string& path) const;

        const ModelAsset* find(const std::string& name) const;

        // imgui stuff
        const std::map<std::string, ModelAsset>& items() const
        {
            return assets_;
        }

        // number of registered names (not scene copies and not unique file paths)
        std::size_t uniqueModels() const
        {
            return assets_.size();
        }

        // number of OBJ disk-read attempts, including reloads
        int diskReads() const
        {
            return diskReads_;
        }

        // successful GPU mesh uploads, including reload candidates
        int gpuUploads() const
        {
            return gpuUploads_;
        }

        // release all cache-owned gpu resources while a valid OpenGL context still exists
        void clear();
        void pollChanges();

        const std::string& reloadStatus() const
        {
            return reloadStatus_;
        }

    private:
        // sorted mapping from model name to modelasset
        std::map<std::string, ModelAsset> assets_;
        // hash mapping from obj path to its text / content
        std::unordered_map<std::string, std::string> objText_;
        // map texture path to stable GPU texture ID
        std::unordered_map<std::string, gl::GLuint> textures_;
        std::unordered_map<std::string, FileWatch> objWatches_;
        std::unordered_map<std::string, FileWatch> mtlWatches_;
        std::unordered_map<std::string, FileWatch> textureWatches_;
        std::string reloadStatus_ = "Assets ready";

        bool buildModel(const std::string& name, const std::string& text, ModelAsset& asset);
        // attempts to read OBJ paths (initial registration and changes)
        int diskReads_ = 0;
        // successful GPU mesh uploads
        int gpuUploads_ = 0;
};
