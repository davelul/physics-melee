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
