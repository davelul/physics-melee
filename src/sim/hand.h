#pragma once
#include <functional>
#include "core/state.h"
// The simple way to fight with a mouse. The mouse looks around; the left button is the blade:
//   click          one cut through the crosshair, the way the mouse was moving
//   hold and draw  the blade follows the mouse and the view stays on the foe
// Knows nothing about devices, so tests can play with it.
struct Hand {
    // set by the owner before step()
    float heft = 1;                      // swingMass() of the weapon
    float lookSens = 1, bladeSens = 1;
    bool invert = false;                 // eyes only: up is still up for the blade
    bool thrusty = false;                // the weapon's natural blow is a stab: a click without a direction thrusts
    bool looking = false;                // bow, spectator, free look: the mouse is only eyes
    float zoom = 1;                      // slower when aiming
    bool lock = false; float lockYaw = 0;
    std::function<float(float yaw, float pitch)> off;   // how far a crosshair there is from the nearest foe, 0 = on him
    bool low = false;                    // the foe lies on the ground: cuts go straight down

    float yaw = 0, pitch = -.10f;
    Vector2 blade{.22f, .12f};
    void step(Vector2 mouse, Intent& in, float dt);     // mouse in counts, y down. Adds yaw, pitch, blade and buttons
    void strike(Vector2 dir);                           // one whole cut along dir (blade space, any length; zero = pick one)
    bool run(Intent& in, float dt);                     // carries an ordered cut on; false when there is none
    void rest(float dt);
    bool stabbing(Intent& in, float dt);                // an ordered thrust: holds its button for a moment
private:
    enum Phase { REST, HOLD, WINDUP, CUT, FOLLOW } phase = REST;
    Vector2 flow{}, a0{}, a1{}, from{}, swept{}, back{};
    float t = 0, T = 0, still = 0, moved = 0; bool was = false, next = false; Vector2 nextDir{}; float stab = 0;
    void look(Vector2 d, float k);
    Vector2 wish() const;
};
