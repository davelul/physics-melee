#pragma once
// Authoritative simulation: Jolt bodies + active ragdolls + weapons. Host only.
// step() order: control(intents) -> pose targets -> drive bodies -> Jolt -> sync into GameState -> combat -> vitals.
#include <memory>
#include "anatomy/anatomy.h"
#include "core/state.h"
#include "rogue/items.h"
#include "world/arena.h"

constexpr float SIM_DT = 1.0f / 120.0f;

// Host-side extras for an actor that clients do not need.
struct ActorSim {
    Intent intent;
    float strength[PART_COUNT];     // 0 limp .. 1 full muscle control, recovers toward 1 (or 0 when disabled)
    float recover = 2.5f;           // strength per second
    float knock = 0;                // seconds left on the ground
    float rise = 1;                 // 0..1 getting up
    float weaponForce = 1;          // stat multiplier (relics, enemy strength)
    float moveSpeed = 4.2f;
    float gait = 0;                 // walk cycle phase
    float dodge = 0, dodgeCd = 0, attackCd = 0, kickT = 0;
    Vector3 vel{};                  // character velocity
    bool grounded = true;
    uint16_t lastHitBy = 0;         // actor id, for kill credit
    float damageMul = 1, bleedMul = 1, armorMul = 1, staminaMul = 1, lifesteal = 0;  // set by the director
};

class SimWorld {
public:
    SimWorld();
    ~SimWorld();
    GameState st;

    // --- setup ---
    void loadArena(uint16_t arena, uint32_t seed);  // clears everything except st.run
    const ArenaDef* arena() const;
    uint16_t spawnActor(const BodyDef& body, Team team, Vector3 pos, float yaw, const uint16_t armor[PART_COUNT]);
    void removeActor(uint16_t id);                  // with all pieces and held weapons
    void removePiece(uint32_t id);
    uint32_t spawnWeapon(uint16_t def, const Xform& x);
    void removeWeapon(uint32_t id);
    void equip(uint16_t actor, uint32_t weapon, int hand);  // hand 0 right, 1 left
    void drop(uint16_t actor, int hand);
    uint32_t spawnProjectile(uint16_t def, uint16_t owner, Vector3 pos, Vector3 vel);
    void setArmor(uint16_t actor, PartId part, uint16_t armorDef);

    // --- per tick ---
    void setIntent(uint16_t actor, const Intent& in);
    void step();
    ActorSim* actorSim(uint16_t id);

    // --- physics services for combat / AI / director ---
    void impulse(uint32_t piece, Vector3 worldPoint, Vector3 impulse);          // N*s
    void weaponImpulse(uint32_t weapon, Vector3 worldPoint, Vector3 impulse);
    void scaleWeaponVelocity(uint32_t weapon, float linear, float angular);
    void weaken(uint16_t actor, PartId part, float strength);                   // drop muscle control, recovers by itself
    void knockdown(uint16_t actor, float seconds);
    void setLimp(uint16_t actor);                                               // death: ragdoll for good
    Vector3 pointVelocity(uint32_t piece, Vector3 worldPoint) const;
    // Cut a piece by a part-local plane. Rebuilds bodies and joints, updates attachment and actor.piece[],
    // emits EV_SPLIT / EV_DISMEMBER. Returns the new piece id, 0 if the plane missed or a sliver would be left.
    uint32_t splitPiece(uint32_t piece, Vector3 n, float d);
    void addWound(uint32_t piece, const Wound& w);
    void addDent(uint32_t piece, const Dent& d);
    void shatterArmor(uint32_t piece);                                          // armour gone, EV_ARMOR_BREAK
    bool rayStatic(Vector3 from, Vector3 to, Vector3* hit = nullptr, Vector3* normal = nullptr) const;
    void emit(const Event& e) { st.events.push_back(e); }

    struct Impl;
    std::unique_ptr<Impl> im;
};
