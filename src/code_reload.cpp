#include "code_reload.hpp"

#include <chrono>
#include <iostream>

#if defined(_WIN32)
    #include <windows.h>
#else
    #include <dlfcn.h>
#endif

namespace
{
    // use LoadLibraryW() to load dll
    void* openLibrary(const std::filesystem::path& path)
    {
        #if defined(_WIN32)
            return reinterpret_cast<void*>(LoadLibraryW(path.c_str()));
        #else
            return dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
        #endif
    }

    // use FreeLibrary() to unload dll
    void closeLibrary(void* library)
    {
        if (!library)
        {
            return;
        }

        #if defined(_WIN32)
                FreeLibrary(reinterpret_cast<HMODULE>(library));
        #else
                dlclose(library);
        #endif
    }

    // use GetProcAddress() to get exported functions address
    template<typename Function>
    Function symbol(void* library, const char* name)
    {
        #if defined(_WIN32)
                return reinterpret_cast<Function>(GetProcAddress(reinterpret_cast<HMODULE>(library), name));
        #else
                return reinterpret_cast<Function>(dlsym(library, name));
        #endif
    }
}

CodeReload::CodeReload()
{
    #if defined(_WIN32)
        source_ = "hotreload/player_logic.dll";
    #elif defined(__APPLE__)
        source_ = "hotreload/player_logic.dylib";
    #else
        source_ = "hotreload/player_logic.so";
    #endif

    source_ = std::filesystem::absolute(source_);
    watch_ = FileWatch(source_);

    if (fileStamp(source_).exists)
    {
        reload();
    }
}

CodeReload::~CodeReload()
{
    closeLibrary(library_);

    std::error_code error;

    if (!loadedCopy_.empty())
    {
        std::filesystem::remove(loadedCopy_, error);
    }
}

void CodeReload::poll()
{
    if (watch_.changed(source_))
    {
        reload();
    }
}

void CodeReload::reload()
{
    // apparently Windows locks dll files while they are loaded
    // so if we loaded og dll directly, xmake could have trouble overwriting it when recompiling
    // so we make a copy
    const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto copy = source_.parent_path() / ("player_logic_live_" + std::to_string(unique) + source_.extension().string());

    std::error_code error;
    std::filesystem::copy_file(source_, copy, error);

    void* candidate = error ? nullptr : openLibrary(copy);
    auto version = candidate ? symbol<PlayerLogicVersionFunction>(candidate, "playerLogicVersion") : nullptr;
    auto update = candidate ? symbol<PlayerLogicFunction>(candidate, "updatePlayerLogic") : nullptr;

    if (!version || !update || version() != PlayerLogicVersion)
    {
        closeLibrary(candidate);

        std::filesystem::remove(copy, error);
        status_ = "Code reload failed (copy/load/ABI); previous movement kept";
        std::cerr << status_ << '\n';

        return;
    }

    // Only switch after validation, on the main thread between updates.
    closeLibrary(library_);

    if (!loadedCopy_.empty())
    {
        std::filesystem::remove(loadedCopy_, error);
    }

    library_ = candidate;
    loadedCopy_ = copy;
    function_ = update;
    ++generation_;
    status_ = "Player logic DLL reloaded: " + std::to_string(unique);
    std::cerr << status_ << '\n';
}
