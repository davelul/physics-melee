#pragma once
#include <memory>
#include "sim/hand.h"
#include "core/state.h"
#include "ui/ui.h"
struct ArenaDef;
// Turns a device (mouse+keyboard or gamepad) into an Intent and a third-person camera.
// The view direction is always exactly (yaw, pitch) through cameraPivot() in sim/world.h, so arrows land on the crosshair.
struct LocalPlayer {
    int slot = 0;
    int gamepad = -1;            // -1 = mouse and keyboard
    float yaw = 0, pitch = -.10f;
    Vector2 blade{.22f, .12f};
    Vector3 camPos{};
    float shake = 0;             // 0..1, decays by itself; anyone may add to it
    Intent gather(const Settings& s, const GameState& st, bool active, float dt);
    Camera3D camera(const GameState& st, float alpha, float dt);    // once per frame, before st.events is cleared
private:
    Hand hand;
    // device
    float speed = 0, rest = 0, held = 0; int skip = 2; uint16_t last = 0;
    float shakeMul = 1;
    // what the camera saw last frame, for gather()
    bool dead = false, ranged = false, aiming = false, lock = false; float lockYaw = 0;
    // camera
    uint16_t actor = 0; uint32_t chest = 0; int watch = 0; bool next = false;
    float deadT = 0, dist = 3, wall = 9, side = 1, height = 1.6f, fov = 64, roll = 0, clock = 0, bob = 0;
    Vector3 feet{}; Vector2 kick{}, kickV{}; bool fresh = true;
    std::shared_ptr<const ArenaDef> arena; uint32_t arenaKey = ~0u;
    void feel(const GameState& st, const Actor* me);
    float clear(Vector3 from, Vector3 dir, float len, float r) const;
};
