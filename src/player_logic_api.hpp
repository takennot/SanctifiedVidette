#pragma once

#include <cstdint>

// Stable ABI across the executable/DLL boundary. Increment version if layout changes.
// API version number used to check compatibility
inline constexpr std::uint32_t PlayerLogicVersion = 1;

// player pos, yaw, pitch
struct PlayerLogicState
{
    float x, y, z, yaw, pitch;
};

// movement commands, sprint & delta time
struct PlayerLogicInput
{
    float forward, right, up, lookYaw, lookPitch, dt;
    std::uint32_t sprint;
};

// stores address of a function
// we call whichever function the pointer points to
// if we change function pointer, we change which compiled code gets exectued
// function pointer type for the movement function
using PlayerLogicFunction = void (*)(PlayerLogicState*, const PlayerLogicInput*);

// Function pointer type for retrieving the librarys API version
using PlayerLogicVersionFunction = std::uint32_t (*)();
