#pragma once
#include "core/state.h"
#include "ui/ui.h"
// Turns a device (mouse+keyboard or gamepad) into an Intent and a third-person camera.
struct LocalPlayer {
    int slot = 0;
    int gamepad = -1;            // -1 = mouse and keyboard
    float yaw = 0, pitch = 0;
    Vector2 blade{0, .1f};
    Vector3 camPos{}; float shake = 0;
    Intent gather(const Settings& s, bool active, float dt);
    Camera3D camera(const GameState& st, float alpha, float dt);
};
