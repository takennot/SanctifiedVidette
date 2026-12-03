#pragma once

#include "components.hpp"
#include "player.hpp"
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

// helper functions for matrix math

// shared by editor, renderer & picker.
// Rz * Ry * Rx.
// Before, the renderer made the matrices internally, but now three parts need the same transformation - normal rendering, picking pass & gizmo.
// if they would accidentally calculate different matrices - object can be picked at one place & shown at another.
// So, this is a helper to create a model matrix
inline glm::mat4 modelMatrix(const Position& position, const Orientation& orientation, const Scale& scale)
{
    // create translation matrix from 4x4 identity matrix
    const glm::mat4 translation = glm::translate(glm::mat4(1.0f), glm::vec3(position.x, position.y, position.z));
    glm::mat4 rotation(1.0f);

    // add the rotation
    rotation = glm::rotate(rotation, glm::radians(orientation.roll), glm::vec3(0, 0, 1));
    rotation = glm::rotate(rotation, glm::radians(orientation.yaw), glm::vec3(0, 1, 0));
    rotation = glm::rotate(rotation, glm::radians(orientation.pitch), glm::vec3(1, 0, 0));

    // lastly scale it up
    // which should follow the M = T * Rz * Ry * Rx * S
    return glm::scale(translation * rotation, glm::vec3(scale.x, scale.y, scale.z));
}

// Local -z of their mesh points in the same direction as their camera.
// Roll is visual only - viewMatrix ignores it so first person controls remain stable.
inline glm::mat4 entityModelMatrix(const Position& position, const Orientation& orientation, const Scale& scale, bool isPlayer)
{
    if (!isPlayer)
    {
        return modelMatrix(position, orientation, scale);
    }

    const glm::mat4 cameraTransform = glm::inverse(viewMatrix(CameraPose{position, orientation}));
    const glm::mat4 rolled = glm::rotate(cameraTransform, glm::radians(orientation.roll), glm::vec3(0, 0, 1));

    return glm::scale(rolled, glm::vec3(scale.x, scale.y, scale.z));
}

// Convert a manipulated player model back to camera yaw/pitch.
// Ordinary Euler decomposition can flip the axes at yaw angles beyond 90 degrees.
inline Orientation playerOrientationFromMatrix(const glm::mat4& matrix, const Orientation& previous)
{
    const glm::vec3 forwardAxis = -glm::vec3(matrix[2]);
    const glm::vec3 rightAxis = glm::vec3(matrix[0]);
    const float forwardLength = glm::length(forwardAxis);
    const float rightLength = glm::length(rightAxis);

    if (!std::isfinite(forwardLength) || !std::isfinite(rightLength) || forwardLength < 0.000001f || rightLength < 0.000001f)
    {
        return previous;
    }

    const glm::vec3 direction = forwardAxis / forwardLength;
    const float horizontal = std::sqrt(direction.x * direction.x + direction.z * direction.z);
    Orientation result = previous;

    if (horizontal > 0.000001f)
    {
        result.yaw = glm::degrees(std::atan2(direction.z, direction.x));
    }

    result.pitch = std::clamp(glm::degrees(std::atan2(direction.y, horizontal)), -89.0f, 89.0f);

    const glm::vec3 cameraForward = forward(result);
    const glm::vec3 cameraRight = glm::normalize(glm::cross(cameraForward, glm::vec3(0, 1, 0)));
    const glm::vec3 cameraUp = glm::cross(cameraRight, cameraForward);
    const glm::vec3 visualRight = rightAxis / rightLength;
    result.roll = glm::degrees(std::atan2(glm::dot(visualRight, cameraUp), glm::dot(visualRight, cameraRight)));

    return result;
}
