// Hostile bytes: mutated and random packets into every decoder. Nothing may crash, hang or leave non-finite state.
#include <cstdio>
#include "anatomy/anatomy.h"
#include "net/net_state.h"
#include "rogue/items.h"
#include "sim/host.h"

static int fails = 0;
#define CHECK(c) do { if (!(c) && fails++ < 20) printf("FAIL line %d: %s\n", __LINE__, #c); } while (0)
using Bytes = std::vector<uint8_t>;

static bool fine(float f) { return std::isfinite(f) && fabsf(f) < 1e7f; }
static bool fine(const Xform& x) { return fine(x.pos.x) && fine(x.pos.y) && fine(x.pos.z) && fabsf(QuaternionLength(x.rot) - 1) < .01f; }
static void inspect(const GameState& st) {
    for (auto& p : st.pieces) CHECK(p.part < PART_COUNT && p.flesh && fine(p.x) && p.armor < armorDefs().size() && p.wounds.size() <= MAX_WOUNDS && p.cuts.size() <= 255);
    for (auto& a : st.actors) CHECK(fine(a.pos.x) && fine(a.hp) && a.body.kind < AK_COUNT && a.player < MAX_PLAYERS && strlen(a.name) < sizeof a.name);
    for (auto& w : st.weapons) CHECK(w.def < weaponDefs().size() && fine(w.x) && w.hand < 2);
    for (auto& p : st.projectiles) CHECK(fine(p.x) && p.def < weaponDefs().size());
    for (auto& e : st.events) CHECK(e.type < EV_COUNT && e.mat < MAT_COUNT && fine(e.pos.x) && std::isfinite(e.mag));
    for (auto& s : st.run.players) CHECK(s.activeSlot < 3 && s.startWeapon < weaponDefs().size() && strlen(s.name) < sizeof s.name);
}

int main() {
    // A few seconds of real traffic to mutate
    Host h(5); h.join(0, "Kåre"); h.join(1, "Siv");
    StateSource src; StateSource::Peer peer;
    std::vector<Bytes> state, snap, fx, out; Bytes b;
    Rng rng(11);
    double now = 0;
    for (int k = 0; k < 120 * 6; k++) {
        Intent in; in.move = {0, 1}; in.blade = {sinf(k * .06f), .1f}; h.input(0, in); h.input(1, in);
        h.tick(); now += SIM_DT;
        GameState& st = h.state();
        if (k == 100) for (auto& p : st.pieces) { Wound w; w.dir = {1, 0, 0}; w.edge = {0, 1, 0}; w.depth = .1f; h.sim.addWound(p.id, w); p.dents.push_back({{0, 0, 0}, {1, 0, 0}, .1f, .02f}); rebuildPieceMeshes(st.actor(p.actor)->body, p); }
        if (k % 60 == 30) h.sim.spawnProjectile(1, 1, {0, 1, 0}, {0, 3, 9});
        if (k % 60 == 40 && !st.projectiles.empty()) { st.projectiles[0].stuckPiece = st.pieces[0].id; st.run.players[0].relics.push_back(0); st.run.players[1].offers.push_back({1, 2, 30, false}); st.pickups.push_back({(uint32_t)k, 1, 2, 3, {1, 0, 1}}); }
        if (k == 200) h.sim.splitPiece(st.actors[0].piece[P_LARM_L], normalize(Vector3{.2f, 1, 0}), .01f);
        src.collect(st);
        if (k == 0) { src.changes(st, now, true, b); src.full(st, now, b); state.push_back(b); }
        else if (src.changes(st, now, false, b)) state.push_back(b);
        if (src.effects(b)) fx.push_back(b);
        st.events.clear();
        if (k % 4 == 0) { src.record(st); src.snapshot(peer, st, st.run.players[0].actor, false, now, 0, out); for (auto& p : out) { snap.push_back(p); CHECK(p.size() <= 1200); } }
    }
    printf("%zu state, %zu snapshot, %zu effect packets; full state %zu bytes for %zu pieces\n", state.size(), snap.size(), fx.size(), state[0].size(), h.state().pieces.size());

    auto feed = [](Replica& r, const Bytes& p) {
        if (p.empty()) return false;
        const uint8_t* d = p.data() + 1; size_t n = p.size() - 1;
        return p[0] == NM_STATE ? r.onState(d, n) : p[0] == NM_SNAP ? r.onSnapshot(d, n) : p[0] == NM_FX && r.onEffects(d, n);
    };
    {   // the untouched stream is accepted and gives the same picture
        Replica r; double t = 1; size_t si = 0;
        for (auto& p : state) { CHECK(feed(r, p)); if (si < snap.size()) { CHECK(feed(r, snap[si])); si++; } t += .01; r.advance(t, 0); }
        while (si < snap.size()) { CHECK(feed(r, snap[si])); si++; t += .02; r.advance(t, 0); }
        for (int k = 0; k < 100; k++) r.advance(t += .02, 0);
        CHECK(r.st.pieces.size() == h.state().pieces.size() && r.st.actors.size() == h.state().actors.size());
        for (auto& p : h.state().pieces) { auto* q = r.st.piece(p.id); CHECK(q && q->cuts.size() == p.cuts.size() && fabsf(q->flesh->volume() - p.flesh->volume()) < 1e-6f); }
        printf("clean run: %d incremental cuts, %d full rebuilds\n", r.meshCuts, r.meshRebuilds);
        CHECK(r.meshCuts > 0);
        inspect(r.st);
    }
    // Every truncation of the big packet must be refused or harmless
    for (size_t n = 0; n < state[0].size(); n += 1 + n / 200) { Replica r; Bytes p(state[0].begin(), state[0].begin() + (long)n); feed(r, p); r.advance(1, 0); inspect(r.st); }
    int accepted = 0, total = 0;
    for (int round = 0; round < 60; round++) {
        Replica r; double t = 1; feed(r, state[0]);
        for (int k = 0; k < 150; k++) {
            auto& pool = rng.chance(.5f) ? state : rng.chance(.9f) || fx.empty() ? snap : fx;
            Bytes p = pool[(size_t)rng.i((int)pool.size())];
            for (int m = rng.i(4); m >= 0; m--) {
                size_t at = (size_t)rng.i((int)p.size()); if (!at) continue;
                switch (rng.i(4)) {
                    case 0: p[at] = (uint8_t)rng.next(); break;
                    case 1: p[at] ^= (uint8_t)(1u << rng.i(8)); break;
                    case 2: p.resize(at); break;
                    default: for (size_t q = at; q < std::min(p.size(), at + 8); q++) p[q] = 255;
                }
                if (p.size() < 2) break;
            }
            if (rng.chance(.1f)) { p.resize(1 + (size_t)rng.i(400)); for (auto& c : p) c = (uint8_t)rng.next(); p[0] = (uint8_t)(NM_STATE + rng.i(3)); }
            total++; accepted += feed(r, p);
            r.advance(t += rng.range(0, .05f), rng.i(5) - 1);
            if (k % 25 == 0) inspect(r.st);
            r.st.events.clear();
        }
        inspect(r.st);
        CHECK(r.st.pieces.size() <= 8192);
    }
    for (int k = 0; k < 20000; k++) {   // what the host reads from clients
        uint8_t d[64]; for (auto& c : d) c = (uint8_t)rng.next();
        ByteReader r(d, (size_t)rng.i(64)); Intent in; ioIntent(r, in);
        CHECK(Vector2Length(in.move) < 1.001f && fabsf(in.blade.x) <= 1 && fabsf(in.blade.y) <= 1 && fabsf(in.yaw) < 3.3f && fabsf(in.pitch) < 1.31f);
        ByteReader q(d, (size_t)rng.i(64)); MetaCommand m; ioMeta(q, m); CHECK(m.type <= MC_EQUIP && strlen(m.text) < sizeof m.text);
    }
    { Intent bad; bad.yaw = NAN; bad.pitch = INFINITY; bad.move = {NAN, 1e30f}; bad.blade = {-5, 7}; Bytes o; ByteWriter w(o); ioIntent(w, bad); ByteReader r(o.data(), o.size()); Intent in; ioIntent(r, in); CHECK(r.ok && fine(in.yaw) && Vector2Length(in.move) < 1.001f); }
    { char s[8] = "ab\xC3"; sanitizeText(s, 8); CHECK(!strcmp(s, "ab")); char u[8] = "\xC3\xA6\x01\xFFz"; sanitizeText(u, 8); CHECK(!strcmp(u, "\xC3\xA6z")); }
    printf("%d of %d broken packets were accepted without harm\n", accepted, total);
    printf(fails ? "%d failures\n" : "ok\n", fails);
    return fails != 0;
}
