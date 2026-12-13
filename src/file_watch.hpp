#pragma once
#include <filesystem>
#include <cstdint>
#include <optional>

// detect file changes
// basically top to bottom
// og file --> remember its timestamp & size
// user save file --> timestamp or size changes
// first observation --> store change as pending
// second observation (same) --> accept change & return true (debouncing, check if some other app is using file)
// reload resource  --> remember new file state

// check every 0.25s


// store if file exists, mod time & size
// A missing file is also a state: deleting/recreating a file triggers a change.
struct FileStamp
{
    bool exists = false;
    std::filesystem::file_time_type modified{};
    std::uintmax_t size = 0;
    bool operator==(const FileStamp&) const = default;
};

// get current information about file with std::filesystem
inline FileStamp fileStamp(const std::filesystem::path& path)
{
    std::error_code error;
    FileStamp stamp;
    stamp.modified = std::filesystem::last_write_time(path, error);

    if (error)
    {
        return {};
    }

    stamp.size = std::filesystem::file_size(path, error);

    if (error)
    {
        return {};
    }

    stamp.exists = true;

    return stamp;
}

// remembers previous state of file & detect changes
// Polling instead of windows specific file notifications
class FileWatch
{
public:
    // store initial state of watched file
    FileWatch() = default;
    explicit FileWatch(const std::filesystem::path& path) : observed_(fileStamp(path)) {}

    // return true if new file state has been observed twice consecutively
    bool changed(const std::filesystem::path& path)
    {
        const FileStamp current = fileStamp(path);

        if (current == observed_)
        {
            pending_.reset();
            return false;
        }

        // Require two consecutive observations. Avoid opening files while an editor or linker is still writing them.
        if (!pending_ || *pending_ != current)
        {
            pending_ = current;
            return false;
        }

        observed_ = current;
        pending_.reset();

        return true;
    }

private:
    FileStamp observed_{};
    std::optional<FileStamp> pending_;
};
