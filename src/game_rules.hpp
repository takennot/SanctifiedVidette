#pragma once

#include "components.hpp"
#include <cstddef>
#include <optional>

// AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA

// because pos is xyz and not vec3, gotta use this
// otherwise if it would be vec3 - return glm::dot(player - goal, player - goal) <= radius * radius;
inline bool withinGoal(const Position& player, const Position& goal, float radius = 2.0f)
{
    const float x = player.x - goal.x;
    const float y = player.y - goal.y;
    const float z = player.z - goal.z;
    return x * x + y * y + z * z <= radius * radius;
}

inline bool anyActivePlayerReachedGoal(const Position& playerOne, const Position& playerTwo, const Position& goal, bool multiplayer)
{
    return withinGoal(playerOne, goal) || (multiplayer && withinGoal(playerTwo, goal));
}

inline std::optional<int> nextLevelAfterGoal(int currentLevel, std::size_t levelCount)
{
    if (currentLevel < 0 || static_cast<std::size_t>(currentLevel) >= levelCount)
    {
        return std::nullopt;
    }

    if (static_cast<std::size_t>(currentLevel) + 1 >= levelCount)
    {
        return std::nullopt;
    }

    return currentLevel + 1;
}
