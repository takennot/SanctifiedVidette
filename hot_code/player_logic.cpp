#include "player_logic_api.hpp"
#include <algorithm>
#include <cmath>

// so we can locate exported functions by name
#if defined(_WIN32)
    #define LOGIC_EXPORT extern "C" __declspec(dllexport)
#else
    #define LOGIC_EXPORT extern "C" __attribute__((visibility("default")))
#endif

// compiled to separate dll
// two export funcs

// returns libs api ver
LOGIC_EXPORT std::uint32_t playerLogicVersion()
{
    return PlayerLogicVersion;
}

// calculate player movement, camera orientation, sprint speed, normalized movement
LOGIC_EXPORT void updatePlayerLogic(PlayerLogicState* state, const PlayerLogicInput* input)
{
    constexpr float radians = 0.017453292519943295f;

    state->yaw += input->lookYaw;
    state->pitch = std::clamp(state->pitch + input->lookPitch, -89.0f, 89.0f);

    const float yaw = state->yaw * radians;
    const float pitch = state->pitch * radians;
    const float forwardX = std::cos(yaw) * std::cos(pitch);
    const float forwardY = std::sin(pitch);
    const float forwardZ = std::sin(yaw) * std::cos(pitch);
    const float rightX = -std::sin(yaw);
    const float rightZ = std::cos(yaw);

    float x = forwardX * input->forward + rightX * input->right;
    float y = forwardY * input->forward + input->up;
    float z = forwardZ * input->forward + rightZ * input->right;

    const float lengthSquared = x * x + y * y + z * z;

    if (lengthSquared > 1.0f)
    {
        const float length = std::sqrt(lengthSquared);
        x /= length;
        y /= length;
        z /= length;
    }

    const float speed = input->sprint ? 12.0f : 5.0f;

    state->x += x * speed * input->dt;
    state->y += y * speed * input->dt;
    state->z += z * speed * input->dt;
}
