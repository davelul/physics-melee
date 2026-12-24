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

// How the muscles move a held weapon.
struct WeaponFeel {
    float inertia;      // kg m^2 about the grip, arms included
    float torque;       // N m available at full strength
    float force;        // N at the grip
    float maxSpin;      // rad/s
    float massEff;      // kg at the grip, arm included
    bool swung;         // steered as a blade (direction + edge roll) rather than as an oriented object
    bool singleEdge;    // +X must lead
};
WeaponFeel weaponFeel(const WeaponDef& d);
bool isRanged(const WeaponDef& d);      // bow or crossbow
bool isMelee(const WeaponDef& d);       // anything that is swung
float bladeReach(const WeaponDef& d);   // rigid length from the grip (flail: the handle)
