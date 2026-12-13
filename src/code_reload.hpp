#pragma once

#include "file_watch.hpp"
#include "player_logic_api.hpp"

#include <string>

// manage loading, replacing, unloading compiled native libs

class CodeReload
{
    public:
        // Determine platform lib path, init its file watcher, attempt init load
        CodeReload();
        // unload active lib & delete temp copy
        ~CodeReload();
        CodeReload(const CodeReload&) = delete;
        CodeReload& operator=(const CodeReload&) = delete;
        // check if compiled lib has changed
        void poll();

        //return currently loaded movement function pointer
        PlayerLogicFunction function() const
        {
            return function_;
        }

        // return a counter that increases after each successful reload
        std::uint64_t generation() const
        {
            return generation_;
        }

        // return current reload msg
        const std::string& status() const
        {
            return status_;
        }
    private:
        void reload();

        std::filesystem::path source_, loadedCopy_;
        FileWatch watch_;
        std::uint64_t generation_ = 0;
        void* library_ = nullptr;
        PlayerLogicFunction function_ = nullptr;
        std::string status_ = "Built-in player movement";
};
