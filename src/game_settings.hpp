#pragma once
#include <glm/glm.hpp>

// shared settings

struct RenderOptions
{
    bool multiplayer = true;
    bool textures = true;
    bool showNormals = false;
    bool shadows = true;
    bool perspective = true;
    bool cullFaces = false;
    // 0 front, 1 back, 2 both
    int faceCullMode = 1;
    // 0 fill, 1 lines, 2 points
    int polygonMode = 0;
    bool customLoader = false;
    float fovDegrees = 70.0f;
    glm::vec3 lightDirection{-0.5f, 0.9f, 0.7f};
};

struct GameSettings
{
    RenderOptions render;
    bool gamepadForP2 = true;
    bool animate = true;
    bool reverseAnimation = false;
    float animationSpeed = 1.0f;
};
