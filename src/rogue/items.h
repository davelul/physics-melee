#pragma once
// Static content tables. Plain data, identical on host and clients. Id 0 is always "none".
#include <vector>
#include "core/ids.h"
#include "core/vec.h"

struct StrikeZone {
    ZoneType type;
    Vector3 a, b;          // segment in weapon space (edge line, or tip direction a->b, or blunt head axis)
    Vector3 out;           // edge/face direction, unit. {0,0,0} = both sides / all around
    float radius;          // blunt radius
    float sharp;           // edge/point sharpness 0..~2 (energy efficiency through tissue)
};
struct WeaponDef {
    uint16_t id;
    const char* name;      // Norwegian display name
    const char* desc;
    WeaponClass cls;
    float mass;            // kg
    float length;          // grip to tip, metres
    float com;             // centre of mass distance from grip
    bool twoHanded;
    Mat mat;
    std::vector<StrikeZone> zones;
    float speed;           // control responsiveness multiplier
    int tier, cost;
    float projSpeed = 0;   // bows / crossbows / thrown
    float projMass = 0;
    float drawTime = 0;
    uint8_t look = 0;      // variant for the model builder
    uint32_t onHit = 0;    // Status bits applied
};
// Weapon space: origin at the right-hand grip, blade along +Y, edge(s) toward +-X, flat faces +-Z.
const std::vector<WeaponDef>& weaponDefs();
const WeaponDef& weaponDef(uint16_t id);   // falls back to id 0 (fist)

struct ArmorDef {
    uint16_t id;
    const char* name;
    uint32_t parts;        // bit per PartId covered
    Mat mat;
    float thickness;       // metres
    float hardness;        // J per cm of cut resistance multiplier
    float hp;              // J absorbed before it shatters
    float weight;          // kg per part
    int tier, cost;
    uint8_t look;
};
const std::vector<ArmorDef>& armorDefs();
const ArmorDef& armorDef(uint16_t id);

struct RelicDef {
    uint16_t id;
    const char* name;
    const char* desc;
    int rarity;            // 0 common .. 3 cursed
    int maxStacks;
};
const std::vector<RelicDef>& relicDefs();
const RelicDef& relicDef(uint16_t id);

struct EnemyDef {
    ActorKind kind;
    const char* name;
    float height, bulk;
    float strength;        // weapon force multiplier
    float moveSpeed;
    float skill;           // 0..1 AI quality
    float poise;
    std::vector<uint16_t> weapons;   // picks one
    std::vector<uint16_t> offhand;   // shields, may be empty
    std::vector<uint16_t> armors;    // each rolled independently
    float armorChance;
    int gold, threat;      // director budget cost
    int minAct;
};
const std::vector<EnemyDef>& enemyDefs();
const EnemyDef& enemyDef(ActorKind k);

struct ClassDef { const char* name; const char* desc; uint16_t weapon, offhand; std::vector<uint16_t> armors; int arrows; };
const std::vector<ClassDef>& classDefs();

enum ItemKind : uint8_t { IK_WEAPON, IK_ARMOR, IK_RELIC, IK_HEAL, IK_ARROWS, IK_GOLD, IK_REPAIR, IK_LIMB };
