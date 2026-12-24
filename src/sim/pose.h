#pragma once
#include "sim/world.h"
struct PoseInput {
    const Actor* a; const ActorSim* s;
    Vector3 feet; Vector3 moveVel;     // world
    const WeaponEntity* right; const WeaponEntity* left;  // currently held (actual transforms)
};
// World-space targets for every part (muscles pull the ragdoll toward these).
void computePose(const PoseInput& in, Xform out[PART_COUNT]);
// Where the held weapon wants to be (grip transform, world).
Xform weaponTarget(const PoseInput& in, int hand);
