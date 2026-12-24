// Weapons, props and projectiles are closed and wound outward; arenas are deterministic, within budget and have free spawns.
#include <cstdio>
#include <cstring>
#include <map>
#include <tuple>
#include "rogue/items.h"
#include "sim/pose.h"
#include "world/arena.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static void checkClosed(const CpuMesh& m, const char* what, int id) {
    using P = std::tuple<int, int, int>;
    auto key = [](Vector3 p) { return P{(int)lroundf(p.x * 2e4f), (int)lroundf(p.y * 2e4f), (int)lroundf(p.z * 2e4f)}; };
    std::map<std::pair<P, P>, int> edge;
    bool finite = true;
    for (auto& v : m.v) finite &= std::isfinite(v.p.x + v.p.y + v.p.z) && fabsf(length(v.n) - 1) < .02f;
    CHECK(finite, "%s %d: bad vertex or normal", what, id);
    for (size_t t = 0; t + 2 < m.i.size(); t += 3) for (int k = 0; k < 3; k++) {
        P a = key(m.v[m.i[t + k]].p), b = key(m.v[m.i[t + (k + 1) % 3]].p);
        if (a == b) continue;
        edge[{a, b}]++; edge[{b, a}]--;
    }
    int open = 0; for (auto& e : edge) open += e.second != 0;
    CHECK(!m.empty() && open == 0, "%s %d: %d open edges of %zu tris", what, id, open, m.i.size() / 3);
    CHECK(m.volume() > 0, "%s %d: volume %g", what, id, m.volume());
}
static bool sameMesh(const CpuMesh& a, const CpuMesh& b) {
    if (a.v.size() != b.v.size() || a.i != b.i) return false;
    for (size_t k = 0; k < a.v.size(); k++) if (memcmp(&a.v[k].p, &b.v[k].p, 12) || a.v[k].shade != b.v[k].shade) return false;
    return true;
}
// distance from a point to a collider, negative inside
static float dist(const ArenaCollider& c, Vector3 p) {
    Vector3 q = c.x.inv(p);
    if (c.shape == ArenaCollider::CYLINDER) return std::max(hypotf(q.x, q.z) - c.half.x, fabsf(q.y) - c.half.y);
    return std::max({fabsf(q.x) - c.half.x, fabsf(q.y) - c.half.y, fabsf(q.z) - c.half.z});
}

constexpr uint32_t SEEDS = 4;

int main() {
    for (auto& d : weaponDefs()) {
        CpuMesh m = buildWeaponMesh(d.id);
        checkClosed(m, "weapon", d.id);
        CHECK(m.i.size() / 3 < 3700, "weapon %d: %zu triangles", d.id, m.i.size() / 3);
        Vector3 lo, hi; m.bounds(lo, hi);
        for (auto& z : d.zones) if (z.type == Z_POINT && d.cls != WC_CROSSBOW) {   // the point must be where it hits
            float best = 1e9f; for (auto& v : m.v) best = std::min(best, length(v.p - z.b));
            CHECK(best < .015f, "weapon %d: point zone %.3f m from the model", d.id, best);
        } else if (z.type == Z_EDGE) for (int k = 0; k <= 8; k++) {
            Vector3 p = lerp(z.a, z.b, k / 8.f); float best = 1e9f;
            for (size_t t = 0; t < m.i.size(); t += 3) for (int e = 0; e < 3; e++) { Vector3 a = m.v[m.i[t + e]].p, b = m.v[m.i[t + (e + 1) % 3]].p, ab = b - a; best = std::min(best, length(p - a - ab * saturate(dot(p - a, ab) / std::max(1e-9f, dot(ab, ab))))); }
            CHECK(best < .045f, "weapon %d: edge zone %.3f m from the model", d.id, best);
        }
        if (d.cls == WC_FLAIL) checkClosed(buildFlailBall(d.id), "flail ball", d.id);
        if (d.projSpeed > 0) { CpuMesh p = buildProjectileMesh(d.id); checkClosed(p, "projectile", d.id); p.bounds(lo, hi); CHECK(fabsf(hi.y) < .03f && lo.y < -.2f, "projectile %d: tip not at the origin (%.3f)", d.id, hi.y); }
        // the documented hold still matches the pose code
        Actor a; ActorSim s{}; s.aimW = 1; WeaponEntity e; e.def = d.id; int hand = d.cls == WC_SHIELD; PoseInput in{&a, &s, {}, {}, hand ? nullptr : &e, hand ? &e : nullptr};
        Vector3 fwd = weaponTarget(in, hand).invDir({0, 0, 1});
        if (d.cls == WC_SHIELD) CHECK(fwd.z > .5f, "shield %d faces the bearer", d.id);
        if (d.cls == WC_BOW) CHECK(fwd.x > .9f, "bow %d does not aim along +X", d.id);
        if (d.cls == WC_CROSSBOW) CHECK(fwd.y > .9f, "crossbow %d does not aim along +Y", d.id);
    }
    for (int t = 1; t < PROP_COUNT; t++) checkClosed(buildPropMesh((PropType)t), "prop", t);

    CHECK(arenaCount() >= 6, "too few arenas");
    for (int id = 0; id < arenaCount(); id++) {
        std::shared_ptr<const ArenaDef> first = buildArena((uint16_t)id, 1);
        for (uint32_t seed = 1; seed <= SEEDS; seed++) {
            auto a = seed == 1 ? first : buildArena((uint16_t)id, seed);
            size_t tris = a->visual->i.size() / 3;
            if (seed == 1) printf("%-16s %6zu tris %3zu colliders %2zu props\n", a->name, tris, a->colliders.size(), a->props.size());
            CHECK(tris < 150000, "%s: %zu triangles", a->name, tris);
            CHECK(a->colliders.size() < 400, "%s: %zu colliders", a->name, a->colliders.size());
            CHECK(a->enemySpawns.size() >= 8 && a->playerSpawns.size() == 4 && a->floorColliders > 0, "%s: spawns", a->name);
            for (auto& v : a->visual->v) if (!std::isfinite(v.p.x + v.p.y + v.p.z + v.n.x + v.n.y + v.n.z)) { CHECK(false, "%s: nan", a->name); break; }
            auto spawns = a->enemySpawns; spawns.insert(spawns.end(), a->playerSpawns.begin(), a->playerSpawns.end());
            for (auto& s : spawns) {
                float g = arenaFloorHeight(*a, s.x, s.z);
                CHECK(fabsf(s.y - g) < .11f, "%s seed %u: spawn at %.2f, floor %.2f", a->name, seed, s.y, g);
                CHECK(hypotf(s.x, s.z) < a->radius + 1, "%s: spawn outside", a->name);
                for (size_t c = (size_t)a->floorColliders; c < a->colliders.size(); c++) if (a->colliders[c].shape != ArenaCollider::MESH)
                    for (float h : {.35f, 1.f, 1.7f}) CHECK(dist(a->colliders[c], s + Vector3{0, h, 0}) > .3f, "%s seed %u: spawn (%.1f %.1f) in collider %zu", a->name, seed, s.x, s.z, c);
                for (auto& p : a->props) if (p.type != PROP_PENDULUM) CHECK(hypotf(p.x.pos.x - s.x, p.x.pos.z - s.z) > .8f, "%s seed %u: spawn on prop %u", a->name, seed, p.type);
            }
            for (float r = 0; r < a->radius; r += .5f) for (int k = 0; k < 16; k++) {   // the walkable disc has a floor without cliffs
                float x = sinf(k * PI / 8) * r, z = cosf(k * PI / 8) * r, h = arenaFloorHeight(*a, x, z);
                CHECK(h > -.36f && h < 2.2f, "%s: floor %.2f at %.1f %.1f", a->name, h, x, z);
            }
        }
        for (int k = 0; k < 4; k++) buildArena((uint16_t)((id + 1 + k) % arenaCount()), 99);   // push it out of the cache
        auto again = buildArena((uint16_t)id, 1);
        CHECK(again != first && sameMesh(*again->visual, *first->visual) && again->colliders.size() == first->colliders.size() && again->props.size() == first->props.size(), "%s: not deterministic", first->name);
        CHECK(!sameMesh(*buildArena((uint16_t)id, 2)->visual, *first->visual), "%s: seed changes nothing", first->name);
    }
    printf(fails ? "%d failures\n" : "ok\n", fails);
    return fails != 0;
}
