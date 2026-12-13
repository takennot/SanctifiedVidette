#pragma once
#include "file_watch.hpp"
#include <string>

// vert & frag shader paths, their filewatch objs & dirty
// Each linked program depends on two source files.
// A shared source can be watched by several programs: each dependent program becomes dirty.
struct ShaderDependencies
{
    std::string vertexPath;
    std::string fragmentPath;
    FileWatch vertexWatch;
    FileWatch fragmentWatch;
    bool dirty = false;

    // init shader paths & file watchers
    ShaderDependencies(const char* vertex, const char* fragment) : vertexPath(vertex), fragmentPath(fragment), vertexWatch(vertex), fragmentWatch(fragment) {}

    // check if any has changed & mark dirty
    void poll()
    {
        const bool vertexChanged = vertexWatch.changed(vertexPath);
        const bool fragmentChanged = fragmentWatch.changed(fragmentPath);
        dirty = dirty || vertexChanged || fragmentChanged;
    }

    // return current dirty & reset it to false
    bool consumeDirty()
    {
        const bool wasDirty = dirty;
        // even a failed compile/link is a consumed attempt
        // so that engine will try again when you next modify the file
        // otherwise it will keep trying compiling same broken shader
        dirty = false;
        return wasDirty;
    }
};
