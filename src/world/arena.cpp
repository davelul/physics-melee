#include "world/arena.h"
#include "rogue/items.h"
// SKELETON arena: a round stone floor with a wall of boxes.
int arenaCount() { return 1; }
std::shared_ptr<const ArenaDef> buildArena(uint16_t id, uint32_t) {
    auto a = std::make_shared<ArenaDef>();
    a->id = id; a->name = "Gropa"; a->radius = 14; a->lightDir = normalize({-.5f, -1, .35f}); a->paper = 0;
    a->visual = std::make_shared<CpuMesh>();
    auto box = [&](Vector3 p, Vector3 h, float yaw) {
        Xform x{p, quatYaw(yaw)};
        a->colliders.push_back({ArenaCollider::BOX, x, h, nullptr});
        a->visual->append(meshBox(h, SURF_STONE), x);
    };
    box({0, -1, 0}, {20, 1, 20}, 0);
    for (int k = 0; k < 24; k++) { float t = k * 2 * PI / 24; box({sinf(t) * 14.5f, 1, cosf(t) * 14.5f}, {1.95f, 2 + (k % 3) * .4f, .5f}, t); }
    for (int k = 0; k < 4; k++) a->playerSpawns.push_back({(k - 1.5f) * 1.5f, 0.05f, -6});
    for (int k = 0; k < 8; k++) { float t = (k - 3.5f) * .3f; a->enemySpawns.push_back({sinf(t) * 11, .05f, cosf(t) * 11}); }
    return a;
}
CpuMesh buildPropMesh(PropType) { return meshBox({.4f, .4f, .4f}, SURF_WOOD); }
CpuMesh buildWeaponMesh(uint16_t id) {
    const WeaponDef& d = weaponDef(id);
    CpuMesh m = meshBox({.022f, (d.length - .08f) * .5f, .005f}, SURF_METAL);
    CpuMesh out;
    out.append(m, {{0, .08f + (d.length - .08f) * .5f, 0}, {0, 0, 0, 1}});
    out.append(meshBox({.1f, .014f, .014f}, SURF_METAL), {{0, .08f, 0}, {0, 0, 0, 1}});
    out.append(meshBox({.014f, d.twoHanded ? .17f : .09f, .014f}, SURF_LEATHER), {{0, d.twoHanded ? -.1f : -.02f, 0}, {0, 0, 0, 1}});
    return out;
}
CpuMesh buildProjectileMesh(uint16_t) { CpuMesh o; o.append(meshBox({.005f, .35f, .005f}, SURF_WOOD), {{0, -.35f, 0}, {0, 0, 0, 1}}); return o; }
