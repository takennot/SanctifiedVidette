#pragma once

#include "input.hpp"

#include <cstddef>
#include <vector>
#include <optional>

// input system, framecommands, forward, right, up, look dir, sprint, recordedframe
// Record resolved commands
// Each recorded frame has both player movement commands, delta time & relevant gameplay settings
struct RecordedFrame
{
    FrameCommands commands;

    float dt = 0;
    float animationFactor = 0;

    bool multiplayer = false;
    bool animate = true;
    bool reverseAnimation = false;

    float animationSpeed = 1.0f;
};

class InputRecording
{
    public:
        enum class Mode { Idle, Recording, Replaying, Paused };

        Mode mode() const
        {
            return mode_;
        }

        bool busy() const
        {
            return mode_ != Mode::Idle;
        }

        bool recording() const
        {
            return mode_ == Mode::Recording;
        }

        bool replaying() const
        {
            return mode_ == Mode::Replaying;
        }

        bool paused() const
        {
            return mode_ == Mode::Paused;
        }

        std::size_t count() const
        {
            return frames_.size();
        }

        std::size_t cursor() const
        {
            return cursor_;
        }

        float duration() const
        {
            return duration_;
        }

        // clear prev recording & enter recording mode
        void start()
        {
            frames_.clear();
            cursor_ = 0;
            duration_ = 0;
            mode_ = Mode::Recording;
        }

        // add frame to recording & + duration
        bool append(const RecordedFrame& frame)
        {
            if (!recording())
            {
                return false;
            }

            // Bound memory use for an accidentally left-running recording.
            if (frames_.size() >= 1'000'000)
            {
                stop();
                return false;
            }

            frames_.push_back(frame);
            duration_ += frame.dt;

            return true;
        }

        // reset playback cursor to beginning
        bool replay()
        {
            if (frames_.empty())
            {
                return false;
            }

            cursor_ = 0;
            mode_ = Mode::Replaying;

            return true;
        }

        // return next recorded frame & advance the cursor
        std::optional<RecordedFrame> next()
        {
            if (!replaying() || cursor_ >= frames_.size())
            {
                return std::nullopt;
            }

            return frames_[cursor_++];
        }

        // pause playback when last frame has been applied
        // Call AFTER applying the recorded frame, including goal progression.
        void finishFrame()
        {
            if (replaying() && cursor_ == frames_.size())
            {
                mode_ = Mode::Paused;
            }
        }

        // return to idle mode without deleting recording
        void stop()
        {
            mode_ = Mode::Idle;
        }
    private:
        Mode mode_ = Mode::Idle;

        std::vector<RecordedFrame> frames_;
        std::size_t cursor_ = 0;

        float duration_ = 0;
};
