#pragma once
#include "sim/world.h"
// Called by SimWorld::step() after physics has been synced into GameState.
struct CombatState;   // persistent cut tracks etc.
struct CombatDeleter { void operator()(CombatState*) const; };
using CombatPtr = std::unique_ptr<CombatState, CombatDeleter>;
CombatPtr makeCombat();
void combatStep(CombatState& c, SimWorld& w, float dt);   // weapon sweeps + projectiles vs pieces -> wounds, splits, events
void vitalsStep(SimWorld& w, float dt);                   // bleeding, disabled limbs, death
