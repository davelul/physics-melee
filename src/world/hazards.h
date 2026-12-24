#pragma once
// Steel, fire and powder in the arena. Host only; call once per tick right after SimWorld::step().
// The physics moves the props (hazardPose in sim/contact.cpp); this decides what they do to people.
//   saw, pendulum   cutting edges that go through whatever they sweep
//   spikes          stab from below when they shoot up, and whoever steps onto raised ones
//   brazier         burns on touch; tipped over it spills embers that burn for a while
//   explosive       a hit, a kick or fire lights the fuse (FUSE_TIME: kick it somewhere useful), a hard hit, an arrow
//                   or another blast sets it off at once
//   barrel          bursts under a hard hit and may hold a little gold or a mouthful of comfort
//   lava            the ring in "Smia" burns the legs and throws people out
#include "sim/world.h"

// "Smia": the ring LAVA_R0..LAVA_R1 is molten, surface at LAVA_Y, bridges at the four gates.
constexpr float LAVA_R0 = 10.9f, LAVA_R1 = 14.2f, LAVA_Y = -.14f;
constexpr uint16_t ARENA_SMIA = 4;
constexpr float FUSE_TIME = 1.5f, BLAST_RADIUS = 4.6f;

void hazardStep(SimWorld& w, float dt);
// Light the fuse of a PROP_EXPLOSIVE (fire arrows, bosses, relics). attacker gets the kills, 0 = nobody.
void lightFuse(SimWorld& w, uint32_t prop, float seconds, uint16_t attacker);
