#pragma once
// Authoritative simulation: Jolt bodies + active ragdolls + weapons. Host only.
// step() order: control(intents) -> pose targets -> drive bodies -> Jolt -> sync into GameState -> combat -> vitals.
#include <memory>
#include "anatomy/anatomy.h"
#include "core/state.h"
#include "rogue/items.h"
#include "world/arena.h"

constexpr float SIM_DT = 1.0f / 120.0f;

// Shoulder the third-person camera orbits around; the simulation needs it to aim bows at the crosshair.
constexpr float CAM_HEIGHT = 1.68f, CAM_SIDE = .60f;
inline Vector3 cameraPivot(const Vector3& feet, float height, float yaw) {
    return feet + Vector3{0, CAM_HEIGHT * height / 1.8f, 0} + yawRight(yaw) * CAM_SIDE;
}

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

    // --- owned by control.cpp / pose.cpp from here on ---
    struct Foot { Vector3 pos{}, from{}, to{}; float yaw = 0, t = 1, dur = .2f, lift = 0; bool swing = false; };
    Foot foot[2];                   // [0] left, [1] right: sole positions in the world, planted between steps
    bool feetInit = false;
    float swing = 0;                // 0..1 how much of a real swing is going on (extends the arm)
    float power = 0, guard = 0;     // 0..1 eased B_ATTACK / B_BLOCK
    float thrustT = 0, thrustCd = 0;// lunge: time since it began (0 = none)
    float punchT[2]{}; int punchHand = 0;
    float aimW = 0;                 // 0..1 bow/crossbow raised
    Vector3 aim{0, 0, 1};           // unit, from the weapon to what the player looks at
    bool aimed = false;             // B_AIMED: the middle of a swing passes through bladeAt
    Vector3 bladeAt{0, 1.2f, 1};    // relative to the feet
    Vector3 stabAt{0, 1.2f, 1};     // the same for a thrust: the middle of the body rather than its edge
    std::vector<Vector2> path;      // what the mouse drew and the blade has yet to follow; actor.blade is path[0]
    float pathLeft = 0, pathWait = 0;        // radians of it beyond path[0]; seconds without progress
    float choke = 0;                // metres the hands have slid up the shaft, for someone inside the head of a long weapon
    uint16_t mark = 0; float markDist = 9;   // whom the swing is meant for, and how far off that spot is
    float handLag = 0;              // added to blade.x for hands and shoulders, so they wait for a heavy weapon
    float twistHip = 0, twistChest = 0;
    Vector3 lean{};                 // world, radians toward x/z
    Vector3 push{};                 // knockback velocity, decays; see SimWorld::shove
    float stumble = 0;              // seconds of poor balance left
    float land = 0, air = 0;        // knee bend after a fall; 0..1 airborne pose
    float breath = 0, time = 0;
    float crawl = 0;                // 0 standing .. 1 on the belly
    float hop = 0;                  // seconds of one-legged hopping left
    bool prone = true;              // which way up the get-up starts
    float idle = 0;                 // seconds without effort (stamina returns)
    float legScore[2]{1, 1};        // 1 sound, .5 foot gone, 0 useless
    uint16_t prevButtons = 0;
    Vector2 prevBlade{};
    float bladeV = 0;              // how fast the blade target moves, units/s; input comes in frames, not ticks
    bool kickHit = false;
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
    void shove(uint16_t actor, Vector3 velocity);                               // knockback: the whole fighter stumbles that way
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
