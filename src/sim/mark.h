#pragma once
// What a player's blade is meant for. The simulation steers the swing through this point, the HUD shows whether it is in reach.
#include "core/state.h"
#include "rogue/items.h"

struct BladeMark {
    uint16_t actor = 0;      // 0: nobody near the crosshair
    uint32_t piece = 0;
    Vector3 at{};            // where the middle of a swing should pass, world space
    Vector3 core{};          // the middle of the trunk behind it, for a thrust; a limb or head under the crosshair counts too
    bool low = false;        // he is lying down, or nearly
    float off = 9;           // radians between the crosshair and its skin, 0 = right on it
    float dist = 0;          // horizontal metres from the fighter to that point
};
// A crosshair on a body means exactly that spot; one that just misses is drawn to the nearest skin.
BladeMark bladeMark(const GameState& st, const Actor& me, float yaw, float pitch);
float standingReach(const Actor& me, const WeaponDef& d, float y = 1.2f);   // horizontal metres where a swing at height y still bites without a step
float lungeReach(const WeaponDef& d);                       // how much further the legs carry it: the shorter the weapon, the longer the leap
float headStart(const WeaponDef& d);                        // metres of shaft before anything sharp or heavy begins
bool stabs(const WeaponDef& d, float dist = 9);             // better at thrusting than at anything else, against someone that far off
// Yaw that puts the crosshair on the nearest foe in view, for the soft lock. False when there is none.
bool lockOn(const GameState& st, const Actor& me, float yaw, float* lockYaw);
