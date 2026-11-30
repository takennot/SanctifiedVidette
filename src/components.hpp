#pragma once
#include <string>

struct Mesh
{
    // asset cache key
    std::string model;
};

// possible values - default, none, path
struct Texture
{
    std::string path = "default";
};

// tbh could just use glm::vec3 and remove the asVec3()
// I dont know what was I cooking here
struct Position
{
    float x = 0, y = 0, z = 0;
};

// commands.player[index].
// in scene file, saved 1 & 2, but parser converts to 0 & 1.
struct Player
{
    // 0 = P1
    // 1 = P2
    int index = 0;
};

// must be unique within each scene.
// used for display & debugging.
struct Name
{
    std::string value;
};

// scale along the local xyz axes
struct Scale
{
  float x = 1, y = 1, z = 1;
};

// current angle in degrees
// For players, roll rotates the mesh only; the camera stays roll-free.
struct Orientation
{
    // degrees
    float yaw = 0, pitch = 0, roll = 0;
};

// how much yaw should change per second.
// todo: add other axises.
struct Rotation
{
    float degreesPerSecond = 0;
};

// Flecs tag, just add this to mark something as a goal.
// todo: expand this component, like requirements (collect x items to unlock or radius).
struct Goal
{

};

// todo later
// health struct
// should have: current health, max health
// add optional descriptor in EntityData
// parse & validate "health" keyword
// attach it in activate
// create query based damage or health system operating on entities with Health component
// if value needs to be displayed (which ofc it does lol), expose a readonly query or accessor
