#pragma once
#include "core/state.h"
#include "cut/mesh.h"

enum PropType : uint16_t { PROP_NONE, PROP_BARREL, PROP_SPIKES, PROP_SAW, PROP_BRAZIER, PROP_CAGE, PROP_COLUMN, PROP_STATUE_HEAD, PROP_EXPLOSIVE, PROP_PENDULUM, PROP_COUNT };

struct ArenaCollider { enum Shape : uint8_t { BOX, CYLINDER, MESH } shape; Xform x; Vector3 half; std::shared_ptr<CpuMesh> mesh; };
struct ArenaDef {
    uint16_t id;
    const char* name;
    float radius;                     // playable radius around the origin
    Vector3 lightDir;                 // direction the light travels
    int paper;                        // 0..n ink/paper palette index for the renderer
    std::vector<ArenaCollider> colliders;
    std::shared_ptr<CpuMesh> visual;  // static scenery, world space
    std::vector<Prop> props;          // initial props
    std::vector<Vector3> enemySpawns, playerSpawns;
};
// Deterministic from (id, seed): host and client build the same arena.
std::shared_ptr<const ArenaDef> buildArena(uint16_t id, uint32_t seed);
int arenaCount();
CpuMesh buildPropMesh(PropType t);
CpuMesh buildWeaponMesh(uint16_t weaponDef);      // weapon space
CpuMesh buildProjectileMesh(uint16_t weaponDef);  // +Y = flight, origin at the tip

// Held orientation, matching weaponTarget() in sim/pose.cpp:
//   bow       limbs along +-Y, the arrow leaves toward +X, the archer (and the string) is at -X
//   crossbow  bolt flies toward +X, top side +Y, limbs along +-Z
//   shield    +Y up, +X the bearer's right, the face looks along SHIELD_OUT_Z * Z
constexpr float SHIELD_OUT_Z = -1;
// Where the string is tied, weapon space; the renderer draws top -> nocking point -> bottom. false if the weapon has no string.
bool bowNocks(uint16_t weaponDef, Vector3& top, Vector3& bottom);
CpuMesh buildFlailBall(uint16_t weaponDef);       // origin at the ball's centre (WeaponEntity::flailHead), chain joins at -Y
