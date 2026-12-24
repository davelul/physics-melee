#pragma once
// Moving and burning things in the arena. Host only; call once per tick after SimWorld::step().
#include "sim/world.h"

// "Smia": the ring LAVA_R0..LAVA_R1 is molten, surface at LAVA_Y, bridges at the four gates.
constexpr float LAVA_R0 = 10.9f, LAVA_R1 = 14.2f, LAVA_Y = -.14f;

void hazardStep(SimWorld& w, float dt);
