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
    uint8_t look = 0;      // variant for the model builder, see WeaponLook
    uint32_t onHit = 0;    // Status bits applied
};
// WeaponDef::look, counted per class. cls + look + mat + length + zones describe the model completely.
// Single-edged weapons and axe/hammer heads face +X. x in an edge zone is the real distance of the edge from the shaft.
// Flails: the ball rests at zone[0].a = {0, length, 0} with radius zone[0].radius; the handle is 55 % of length, the rest is chain.
// Shields: grip at the origin, face normal +Z, zone[0] is the rim/boss; length = half height + a little.
namespace WeaponLook {
enum Fist : uint8_t { FIST_HAND };
enum Dagger : uint8_t { DAG_RONDEL, DAG_SEAX, DAG_CLEAVER, DAG_NEEDLE, DAG_SERPENT };
enum Sword : uint8_t {       // one- and two-handed
    SW_CROSS,                // straight, cross guard
    SW_FALCHION,             // broad curved single edge
    SW_VIKING,               // lobed pommel, short guard, broad fuller
    SW_RAPIER,               // thin blade, cup hilt
    SW_EXECUTIONER,          // broad, blunt square tip
    SW_MOON,                 // long gentle curve, small round guard
    SW_WAVY,                 // flame-shaped edges
    SW_BONESAW,              // serrated plate in a wooden handle
    SW_OBSIDIAN,             // wooden paddle with stone teeth along both sides
    SW_ICE,                  // jagged frozen crystal
    SW_EMBER,                // cracked black blade with glowing seams
    SW_VAMPIRE,              // thorny, hollow channel down the middle
    SW_ROYAL,                // gilded, crown-shaped guard
    SW_ZWEI,                 // ricasso with parrying hooks
};
enum Axe : uint8_t { AX_HAND, AX_BEARDED, AX_DANE, AX_DOUBLE, AX_WOOD, AX_BUTCHER /* cleaver blade on a pole */ };
enum Mace : uint8_t { MA_CLUB, MA_FLANGED, MA_SPIKED, MA_HAMMER, MA_PAN, MA_FISH, MA_ARM };
enum Hammer : uint8_t { HA_BEAK, HA_MAUL, HA_ANVIL, HA_SAINT /* stone head of a statue */, HA_METEOR, HA_BELL, HA_LEG /* severed leg */ };
enum Flail : uint8_t { FL_WOOD, FL_BALL, FL_SPIKED };
enum Spear : uint8_t { SP_LEAF, SP_FORK, SP_WINGED, SP_TRIDENT };
enum Pole : uint8_t { PO_HALBERD, PO_GLAIVE, PO_BARDICHE };
enum Scythe : uint8_t { SC_FARM, SC_DEATH };
enum Bow : uint8_t { BO_SHORT, BO_LONG, BO_WAR, BO_STORM /* antler */, XB_LIGHT = 0, XB_SIEGE = 1 };
enum Shield : uint8_t { SH_BUCKLER, SH_ROUND, SH_KITE, SH_TOWER, SH_LID };
enum Thrown : uint8_t { TH_KNIFE, TH_AXE, TH_JAVELIN };
}
// Weapon ids the code refers to by name (the rest is only table data).
enum WeaponId : uint16_t { WID_FIST = 0, WID_LONGSWORD = 1, WID_SHORTSWORD = 2, WID_ARM = 58, WID_LEG = 59 };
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
    uint8_t look;          // see ArmorLook
    uint8_t set = 0;       // ArmorSet index, 0 = none
};
namespace ArmorLook {
enum : uint8_t {
    PLAIN,                 // follows the body
    HOOD, KETTLE /* wide brim */, NASAL, GREAT_HELM /* bucket, eye slit */, HOUNSKULL /* pointed visor */, HORNED, CROWN, SKULL, EXECUTIONER_HOOD,
    PADDED /* quilted */, RIVETED, LAMELLAR, FLUTED /* ridged plate */, FUR, RIBS /* bones strapped on */, APRON, SPIKED
};
}
const std::vector<ArmorDef>& armorDefs();
const ArmorDef& armorDef(uint16_t id);

// Wearing `need` different pieces of a set gives the bonus (applied by the director).
struct ArmorSet { const char* name; const char* desc; int need; };
const std::vector<ArmorSet>& armorSets();

struct RelicDef {
    uint16_t id;
    const char* name;
    const char* desc;
    int rarity;            // 0 common .. 3 cursed
    int maxStacks;
};
const std::vector<RelicDef>& relicDefs();
const RelicDef& relicDef(uint16_t id);
// Order must match the table in items.cpp.
enum RelicId : uint16_t {
    RL_NONE,
    // common
    RL_WHETSTONE, RL_THICK_HIDE, RL_BLOOD_SAUSAGE, RL_JESTER_FEET, RL_SMITH_ARM, RL_OX_HEART, RL_VULTURE, RL_QUIVER, RL_PORRIDGE,
    RL_IRON_BOOTS, RL_THORNS, RL_RATTLE_BONES, RL_BLOOD_THIRST, RL_PICKPOCKET, RL_OILED_STEEL,
    // uncommon
    RL_SPARE_PART, RL_BUTCHER_THUMB, RL_VAMPIRE_TOOTH, RL_HEADHUNTER, RL_POWDER_SKULL, RL_THIRD_BLOW, RL_SPLIT_ARROW, RL_VENOM,
    RL_EMBER, RL_FROST, RL_WIND_CLOAK, RL_CORPSE_THROWER, RL_SHADOW_EDGE, RL_BERSERK, RL_LAST_WORD, RL_GRAVITY, RL_CHAIN_LIGHTNING,
    RL_RUST, RL_THUNDER_ROLL, RL_DOOM_BELL,
    // rare
    RL_PHOENIX, RL_KINGSLAYER, RL_DEATH_DANCE, RL_JANUS, RL_GALLOWS_HUMOUR, RL_BLOOD_BOND, RL_SKELETON_KEY, RL_LIMB_KING, RL_TWIN_HANDS,
    // cursed
    RL_GLASS_CANNON, RL_BLOOD_PACT, RL_LEAD_EDGE, RL_DWARF, RL_GIANT, RL_BAD_BARGAIN, RL_DEVIL_DIE, RL_THORN_CROWN,
    RL_COUNT
};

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
    int gold, threat;      // reward / director budget cost
    int minAct;
};
const std::vector<EnemyDef>& enemyDefs();
const EnemyDef& enemyDef(ActorKind k);

struct ClassDef { const char* name; const char* desc; uint16_t weapon, offhand; std::vector<uint16_t> armors; int arrows; };
const std::vector<ClassDef>& classDefs();

enum ItemKind : uint8_t { IK_WEAPON, IK_ARMOR, IK_RELIC, IK_HEAL, IK_ARROWS, IK_GOLD, IK_REPAIR, IK_LIMB };
// What one purchase or pickup of these kinds gives.
constexpr int ARROWS_PER_BUNDLE = 12;
constexpr int GOLD_PER_OFFER = 25;
