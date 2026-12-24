#pragma once
#include "sim/world.h"
// Called by SimWorld::step() after physics has been synced into GameState.
struct CombatState;   // persistent cut tracks, injuries, timers
struct CombatDeleter { void operator()(CombatState*) const; };
using CombatPtr = std::unique_ptr<CombatState, CombatDeleter>;
CombatPtr makeCombat();
void combatStep(CombatState& c, SimWorld& w, float dt);   // weapon sweeps + projectiles vs pieces -> wounds, splits, events
void vitalsStep(SimWorld& w, float dt);                   // bleeding, disabled limbs, death

// ---- for hazards, kicks, explosions, relics and the director --------------------------------------------------
// attacker = actor id for kill credit, 0 = the arena. All positions and directions are world space.
// `status` = Status bits to put on the victim (ST_BURN, ST_POISON, ST_STUN, ST_FROZEN, ST_BLEED, ST_BLIND).

// Blunt blow of `energy` joule from a striker of `radius` metres travelling along dir.
void hurtBlunt(SimWorld& w, uint32_t piece, Vector3 pos, Vector3 dir, float energy, float radius, uint16_t attacker, uint32_t status = 0);
// Spike of `width` metres pushed in along dir from pos (a point on or outside the skin). Returns the depth reached.
float hurtStab(SimWorld& w, uint32_t piece, Vector3 pos, Vector3 dir, float energy, float width, uint16_t attacker, uint32_t status = 0);
// A cutting edge that moves from a0-b0 to a1-b1 this tick (saw blade, pendulum). Cuts add up from tick to tick.
// Returns the energy spent, 0 = missed.
float hurtSlice(SimWorld& w, uint32_t piece, Vector3 a0, Vector3 b0, Vector3 a1, Vector3 b1, float energy, uint16_t attacker);
// Blast: throws, crushes and at close range tears bodies apart. Does not emit EV_EXPLOSION.
void hurtExplosion(SimWorld& w, Vector3 pos, float radius, float energy, uint16_t attacker, uint32_t status = 0);
void applyStatus(SimWorld& w, uint16_t actor, uint32_t bits, float seconds = 0);   // 0 = the usual duration
// Adds blood and mends injuries. amount 1 = as good as new (missing limbs stay missing). Also ends ST_DOWN's cause:
// clearing ST_DOWN or raising Actor.blood by hand has the same effect on the next tick.
void healActor(SimWorld& w, uint16_t actor, float amount);
