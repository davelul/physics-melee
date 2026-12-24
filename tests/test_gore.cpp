// Headless stress of the gore system against the real simulation: no crashes, budgets hold, everything comes to rest.
#include <ctime>
#include <cstdio>
#include <map>
#include "../src/gore/blood.cpp"
#include "../src/gore/gore.cpp"
#include "../src/gore/ground.cpp"
#include "../src/gore/organ_mesh.cpp"
#include "../src/gore/organs.cpp"
#include "../src/gore/rope.cpp"
#include "sim/world.h"
#include "world/arena.h"
#define CHECK(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); return 1; } } while (0)

static bool finite(Vector3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && length(v) < 500; }
static bool closed(const CpuMesh& m) {        // every edge used once in each direction, after welding by position
    std::map<std::pair<int, int>, int> e; std::map<std::tuple<int, int, int>, int> weld; std::vector<int> id;
    for (auto& v : m.v) id.push_back(weld.try_emplace({(int)lroundf(v.p.x * 2e5f), (int)lroundf(v.p.y * 2e5f), (int)lroundf(v.p.z * 2e5f)}, (int)weld.size()).first->second);
    for (size_t t = 0; t + 2 < m.i.size(); t += 3) for (int k = 0; k < 3; k++) { int a = id[m.i[t + k]], b = id[m.i[t + (k + 1) % 3]]; if (a == b) continue; a < b ? e[{a, b}]++ : e[{b, a}]--; }
    for (auto& [k, n] : e) if (n) return false;
    return true;
}
static int validate(const Gore& g) {
    CHECK(g.drops.size() <= (size_t)Blood::MAX_DROPS);
    CHECK(g.newDecals.size() <= (size_t)Blood::MAX_DECALS + 64);
    for (auto& d : g.drops) CHECK(finite(d.pos) && finite(d.vel) && d.size > 0);
    for (auto& d : g.newDecals) CHECK(finite(d.pos) && finite(d.dir) && d.size > 0 && fabsf(length(d.normal) - 1) < .01f);
    std::map<uint64_t, const CpuMesh*> keys;
    for (auto& e : g.extra) {
        CHECK(e.mesh && !e.mesh->empty() && finite(e.x.pos) && fabsf(QuaternionLength(e.x.rot) - 1) < .01f);
        auto [it, fresh] = keys.try_emplace(e.key, e.mesh); CHECK(fresh || it->second == e.mesh);
        for (auto& v : e.mesh->v) CHECK(finite(v.p) && finite(v.n));
        for (auto i : e.mesh->i) CHECK(i < e.mesh->v.size());
    }
    return 0;
}

int main() {
    for (int k = 0; k < OG_METAL; k++) for (int v = 0; v < OG_VARIANTS; v++) {
        const OrganShape& s = organShape((OrganKind)k, v);
        CHECK(s.parts > 0);
        for (int p = 0; p < s.parts; p++) { CHECK(s.mesh[p]->volume() > 0); CHECK(closed(*s.mesh[p])); }
        OrganShape a, b; Vector3 oa, ob;
        CHECK(sliceOrgan(s, {.3f, 1, .2f}, 0, a, b, oa, ob));
        CHECK(a.parts >= 2 && b.parts >= 2);
    }
    {   // a loose gut falls, heaps up, comes to rest on the floor and can be chopped in two
        Ground gr; gr.build(*buildArena(0, 3));
        Rope rope; Rng rr(2); rope.init(Rope::GUT, 80, rr);
        for (int k = 0; k < rope.n; k++) rope.p[k] = {k * .01f, 1 + .03f * (k % 3), .02f * (k % 5)};
        const Xform* none2[2]{}; Vector3 zero[2]{};
        for (int k = 0; k < 900 && !rope.asleep; k++) rope.step(.01f, gr, nullptr, 0, none2, zero);
        CHECK(rope.asleep);
        for (int k = 0; k < rope.n; k++) CHECK(finite(rope.p[k]) && rope.p[k].y > -.1f && rope.p[k].y < .4f);
        for (int k = 0; k + 1 < rope.n; k++) CHECK(length(rope.p[k + 1] - rope.p[k]) < rope.spacing * 1.5f);
        rope.buildMesh(); CHECK(closed(rope.mesh));
        Vector3 c = rope.p[40], at;
        CHECK(rope.slice(c + Vector3{0, .3f, -.5f}, c + Vector3{0, .3f, .5f}, c + Vector3{0, -.3f, -.5f}, c + Vector3{0, -.3f, .5f}, .03f, at));
        CHECK(!rope.asleep && rope.cuts == 1);
        rope.buildMesh(); CHECK(closed(rope.mesh));
    }
    SimWorld w; w.loadArena(0, 3);
    Gore g; g.loadArena(0, 3);
    Rng r(4); uint16_t none[PART_COUNT]{};
    std::vector<uint16_t> ids;
    double worst = 0, total = 0; int frames = 0; size_t maxDrops = 0, maxExtra = 0;
    auto frame = [&](float dt) {
        auto t = std::clock();
        g.update(w.st, dt);
        double ms = (std::clock() - t) * 1000.0 / CLOCKS_PER_SEC;   // CPU time: the machine may be busy
        worst = std::max(worst, ms); total += ms; frames++;
        maxDrops = std::max(maxDrops, g.drops.size()); maxExtra = std::max(maxExtra, g.extra.size());
        w.st.events.clear();
        return validate(g);
    };
    // A massacre: twelve fighters chopped at random, with variable frame time and slow motion
    for (int round = 0; round < 3; round++) {
        for (auto id : ids) w.removeActor(id);          // corpses vanish while ropes are still anchored in them
        ids.clear();
        for (int k = 0; k < 12; k++) { BodyDef b; b.seed = k + 1; b.height = r.range(1.6f, 2.2f); b.bulk = r.range(.85f, 1.4f); ids.push_back(w.spawnActor(b, TEAM_ENEMIES, {(k % 4 - 1.5f) * 1.6f, .02f, (k / 4 - 1) * 1.6f}, r.range(0, 6), none)); }
        for (int f = 0; f < 200; f++) {
            float dt = f % 50 < 10 ? .003f : f % 7 == 0 ? .05f : f % 31 == 0 ? 0 : 1 / 60.f;
            for (int s = (int)(dt / SIM_DT); s > 0; s--) w.step();
            if (f % 3 == 0 && f < 120 && !w.st.pieces.empty()) {
                Piece p = w.st.pieces[r.i((int)w.st.pieces.size())];
                Vector3 n = r.unit(), v = r.unit() * 9, l = r.unit() * .03f;
                w.emit({EV_CUT, M_MUSCLE, 0, p.id, 0, p.x.apply(l), v, p.x.dir(n), 250});
                w.splitPiece(p.id, n, dot(n, l));
            }
            if (f % 11 == 0) { Piece p = w.st.pieces[r.i((int)w.st.pieces.size())]; for (Mat m : {M_GUT, M_LUNG, M_EYE, M_BRAIN, M_SPINE, M_KIDNEY}) w.emit({EV_ORGAN_SPILL, M_NONE, (int16_t)m, p.id, 0, p.x.pos, r.unit(), {}, 1}); w.emit({EV_BONE_BREAK, M_BONE, 0, p.id, 0, p.x.pos, r.unit(), {}, 100}); }
            if (f % 17 == 0) for (int e = 1; e < EV_COUNT; e++) w.emit({(EvType)e, M_STEEL, 3, 999999u, 888888u, {}, {}, {}, 1e6f});   // stale ids
            if (int e = frame(dt)) return e;
        }
    }
    printf("12 fighters: avg %.3f ms, worst %.2f ms, max drops %zu, max extra %zu\n", total / frames, worst, maxDrops, maxExtra);
    // Left alone, everything must fall asleep and stop changing meshes
    for (int f = 0; f < 60 * 14; f++) { if (f % 2) w.step(); if (int e = frame(1 / 60.f)) return e; }
    std::map<uint64_t, uint32_t> revs; for (auto& e : g.extra) revs[e.key] = e.rev;
    int changing = 0;
    for (int f = 0; f < 20; f++) { if (int e = frame(1 / 60.f)) return e; }
    for (auto& e : g.extra) changing += !revs.count(e.key) || revs[e.key] != e.rev;
    printf("after 14 s: %d of %zu meshes still moving, %zu drops\n", changing, g.extra.size(), g.drops.size());
    CHECK(changing <= (int)g.extra.size() / 5);
    // Ink mode and arena change
    g.enabled = false;
    w.emit({EV_CUT, M_MUSCLE, 0, w.st.pieces[0].id, 0, {0, 1, 0}, {5, 0, 0}, {0, 1, 0}, 200});
    if (int e = frame(1 / 60.f)) return e;
    CHECK(g.extra.empty() && !g.drops.empty());
    for (auto& d : g.drops) if (d.age < .01f) CHECK(d.color.r < 60);
    g.enabled = true; w.loadArena(0, 9); g.loadArena(0, 9);
    if (int e = frame(1 / 60.f)) return e;
    CHECK(g.extra.empty());
    printf("ok\n");
    return 0;
}
