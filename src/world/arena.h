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
    int floorColliders = 0;           // colliders[0..floorColliders) are ground, stairs and ramps; the rest are walls and obstacles
};
// Deterministic from (id, seed): host and client build the same arena.
std::shared_ptr<const ArenaDef> buildArena(uint16_t id, uint32_t seed);
int arenaCount();
// Ground height at (x, z) including stairs and platforms, ignoring obstacles. 0 outside the floor.
float arenaFloorHeight(const ArenaDef& a, float x, float z);
// Origins: barrels, cage, column segment and statue head at their centre (dynamic bodies); brazier and saw at floor
// level (local Y = 0 is the floor); spikes at floor level when raised, sunk by SPIKE_RISE when hidden (hazardPose in sim/contact.cpp); the pendulum at its pivot, hanging along -Y and swinging about local Z.
constexpr float PENDULUM_LEN = 5.9f, PENDULUM_BLADE = .95f;   // pivot to lowest point of the edge; radius of the edge arc
constexpr float SPIKE_RISE = .55f;                             // spikes hide at floor level and shoot up this far
CpuMesh buildPropMesh(PropType t);
CpuMesh buildWeaponMesh(uint16_t weaponDef);      // weapon space
CpuMesh buildProjectileMesh(uint16_t weaponDef);  // +Y = flight, origin at the tip

// Held orientation, matching weaponTarget() in sim/pose.cpp:
//   bow       limbs along +-Y, the arrow leaves toward +X, the archer (and the string) is at -X
//   crossbow  the bolt flies toward +Y, top side +Z, limbs along +-X; grip and trigger at the origin
//   shield    +Y up, the face looks along +Z
// Where the string is tied, weapon space; the renderer draws top -> nocking point -> bottom. false if the weapon has no string.
bool bowNocks(uint16_t weaponDef, Vector3& top, Vector3& bottom);
CpuMesh buildFlailBall(uint16_t weaponDef);       // origin at the ball's centre (WeaponEntity::flailHead), chain joins at -Y
