// The simple controls: does a click under the crosshair land, with every sort of weapon, and does the hand behave?
#include <cstdio>
#include "sim/hand.h"
#include "sim/ai_motion.h"
#include "sim/mark.h"
#include "sim/world.h"

static int fails = 0;
#define CHECK(x, ...) do { if (!(x)) { fails++; printf("FEIL %s:%d %s ", __FILE__, __LINE__, #x); printf(__VA_ARGS__); puts(""); } } while (0)

struct Duel {
    SimWorld w; uint16_t p, e; Hand h;
    Duel(int weapon, float dist, uint32_t seed) {
        w.loadArena(0, 1);
        BodyDef pb; pb.kind = AK_PLAYER; BodyDef eb; eb.kind = AK_PEASANT; eb.seed = seed;
        p = w.spawnActor(pb, TEAM_PLAYERS, {0, 0, 0}, 0, nullptr); e = w.spawnActor(eb, TEAM_ENEMIES, {0, 0, dist}, PI, nullptr);
        w.st.actor(p)->player = 0; w.st.run.players[0].connected = true; w.st.run.players[0].actor = p;
        w.equip(p, w.spawnWeapon(weapon, {{0, 1, 0}, {0, 0, 0, 1}}), 0); w.actorSim(p)->moveSpeed = 4.2f;
        h.heft = swingMass(weaponDef(weapon));
        h.off = [this](float y, float q) { return bladeMark(w.st, *w.st.actor(p), y, q).off; };
        for (int k = 0; k < 90; k++) step({}, false);
    }
    void look() {                                        // crosshair on the chest
        const Piece* c = w.st.piece(w.st.actor(e)->piece[P_CHEST]); if (!c) return;
        for (int k = 0; k < 6; k++) { const Vector3 q = c->x.pos - cameraPivot(w.st.actor(p)->pos, 1.8f, h.yaw); h.yaw = atan2f(q.x, q.z); h.pitch = atan2f(q.y, hypotf(q.x, q.z)); }
    }
    float step(Vector2 mouse, bool click, uint16_t extra = 0, int every = 2) {     // a frame; returns the hardest blow on the foe
        const Actor* a = w.st.actor(p); const WeaponEntity* we = w.st.weapon(a->weapon[0]); float best = 0;
        const BladeMark m = bladeMark(w.st, *a, h.yaw, h.pitch);
        h.thrusty = we && stabs(weaponDef(we->def), m.actor ? m.dist : 9); h.low = m.low; h.lock = lockOn(w.st, *a, h.yaw, &h.lockYaw);
        Intent in; in.buttons = extra | (click ? B_ATTACK : 0); h.step(mouse, in, SIM_DT * every); last = in;
        for (int k = 0; k < every; k++) {
            w.setIntent(p, in); w.step();
            for (auto& ev : w.st.events) if (ev.type == EV_CUT || ev.type == EV_STAB || ev.type == EV_CRUSH) if (const Piece* q = w.st.piece(ev.a); q && q->actor == e) best = std::max(best, ev.mag);
            w.st.events.clear();
        }
        return best;
    }
    Intent last;
};

int main() {
    // one click each, from just inside the reach that the ring on the screen promises
    struct { int id; float dist; const char* name; } W[] = {{1, 1.9f, "langsverd"}, {2, 1.7f, "kortsverd"}, {3, 1.6f, "rondelldolk"}, {7, 1.8f, "våpensverd"}, {9, 1.9f, "kårde"}, {17, 1.7f, "håndøks"}, {23, 1.7f, "klubbe"}, {30, 1.7f, "kjedeklubbe"}, {32, 1.9f, "spyd"}, {36, 2.f, "hellebard"}, {39, 1.9f, "slagsverd"}};
    int all = 0, hits = 0;
    for (auto& x : W) for (int every : {2, 6}) {         // 60 and 20 frames per second
        int n = 0;
        for (int run = 0; run < 4; run++) {
            Duel d(x.id, x.dist, run + 2); d.look();
            const float side = run % 2 ? 1.f : -1.f; float best = 0;
            for (int k = 0; k < 120; k += every) best = std::max(best, d.step(k > 0 && k < 7 ? Vector2{side * 12.f * every, 4} : Vector2{}, k > 5 && k < 14, 0, every));
            n += best > 12;
        }
        all += 4; hits += n;
        CHECK(n >= 2, "%s traff %d av 4 ved %.1f m med %d bilder/s", x.name, n, x.dist, 120 / every);
    }
    printf("klikk innen rekkevidde: %d av %d traff\n", hits, all);
    CHECK(hits >= all * 85 / 100, "%d av %d", hits, all);

    {   // the eyes come back to where they were before the flick that aimed the cut
        Duel d(1, 1.8f, 2); d.look(); const float yaw = d.h.yaw;
        for (int k = 0; k < 4; k++) d.step({45, 0}, false);
        CHECK(fabsf(d.h.yaw - yaw) > .25f, "%f", d.h.yaw - yaw);
        for (int k = 0; k < 30; k++) d.step({}, k < 4);
        CHECK(fabsf(d.h.yaw - yaw) < .12f, "%f", d.h.yaw - yaw);
    }
    {   // held and drawn, the blade follows the mouse and the view stays
        Duel d(1, 9, 2); const float yaw = d.h.yaw;
        for (int k = 0; k < 12; k++) d.step({20, 0}, true);
        CHECK(d.h.blade.x > .8f, "%f", d.h.blade.x); CHECK(fabsf(d.h.yaw - yaw) < .2f, "%f", d.h.yaw - yaw);
    }
    {   // the guard calls off a cut; a turned-over eye does not turn the blade over
        Duel d(1, 9, 2);
        for (int k = 0; k < 6; k++) d.step({}, k < 3);
        d.step({}, false, B_BLOCK); d.step({}, false); CHECK(!(d.last.buttons & B_ATTACK), "%x", d.last.buttons);
        d.h.invert = true; const float p = d.h.pitch; d.step({0, -50}, false); CHECK(d.h.pitch < p, "%f %f", d.h.pitch, p);
    }
    {   // nobody there: the blade still swings
        Duel d(1, 9, 2); float lo = 1, hi = -1;
        for (int k = 0; k < 50; k++) d.step({}, k < 4), lo = std::min(lo, d.h.blade.x), hi = std::max(hi, d.h.blade.x);
        CHECK(lo < -.8f && hi > .8f, "%f %f", lo, hi);
    }
    printf(fails ? "%d feil\n" : "ok\n", fails);
    return fails != 0;
}
