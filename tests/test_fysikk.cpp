// Headless checks of how fighters stand, swing, fall, crawl, shoot and clash.
#include <chrono>
#include <cstdio>
#include <functional>
#include "sim/world.h"

static int fails = 0;
static void check(bool ok, const char* what, float v = 0) { printf("%s %-52s %.3f\n", ok ? "  ok " : "FAIL ", what, v); fails += !ok; }
static const uint16_t NONE[PART_COUNT]{};
static uint16_t spawn(SimWorld& w, Vector3 p, float yaw, int weapon, int off = 0, Team t = TEAM_PLAYERS, float height = 1.8f) {
    BodyDef b; b.seed = 3; b.height = height; b.bulk = height / 1.8f;
    uint16_t id = w.spawnActor(b, t, p, yaw, NONE);
    if (weapon) w.equip(id, w.spawnWeapon((uint16_t)weapon, {}), 0);
    if (off) w.equip(id, w.spawnWeapon((uint16_t)off, {}), 1);
    return id;
}
static Piece* part(SimWorld& w, uint16_t a, PartId p) { return w.st.piece(w.st.actor(a)->piece[p]); }
static float tipSpeed(const WeaponEntity& e) { Vector3 t{0, weaponDef(e.def).length, 0}; return length(e.x.apply(t) - e.prevX.apply(t)) / SIM_DT; }
static void run(SimWorld& w, float sec, const std::function<void(float)>& f) { int n = (int)(sec / SIM_DT); for (int k = 0; k < n; k++) { f(k * SIM_DT); w.step(); } }
static int count(SimWorld& w, EvType t) { int n = 0; for (auto& e : w.st.events) n += e.type == t; return n; }

static void standing(int weapon, int off, float height) {
    SimWorld w; w.loadArena(0, 1);
    uint16_t a = spawn(w, {0, .02f, 0}, 0, weapon, off, TEAM_PLAYERS, height);
    float lo = 9, hi = 0, fast = 0, spin = 0;
    run(w, 6, [&](float t) {
        if (t < 1) return;
        float y = part(w, a, P_HEAD)->x.pos.y; lo = std::min(lo, y); hi = std::max(hi, y);
        for (auto& p : w.st.pieces) fast = std::max(fast, length(p.vel)), spin = std::max(spin, length(p.angVel));
        for (auto& e : w.st.weapons) fast = std::max(fast, length(e.vel));
    });
    printf("standing with %s, %.2f m\n", weaponDef((uint16_t)weapon).name, height);
    check(hi - lo < .03f, "head stays level (m)", hi - lo);
    check(hi > .80f * height, "stands upright (m)", hi);
    check(fast < .14f && spin < .5f, "no jitter (m/s)", fast);
}
struct Swing { float peak, reach, slip, spin; };
static Swing swingOf(int weapon, bool power) {
    SimWorld w; w.loadArena(0, 1);
    uint16_t a = spawn(w, {0, .02f, 0}, 0, weapon);
    Swing s{};
    run(w, 4.2f, [&](float t) {
        Intent in; float c = fmodf(t, 1.4f);         // wind up, cut across in 0.12 s, rest; once each way and once from above
        float u = c < .7f ? 1.f : std::max(-1.f, 1 - (c - .7f) / .06f); int k = (int)(t / 1.4f);
        in.blade = k == 0 ? Vector2{u, .05f} : k == 1 ? Vector2{-u, .05f} : Vector2{.1f, u};
        if (power) in.buttons = B_ATTACK;
        w.setIntent(a, in);
        if (t < .4f) return;
        WeaponEntity* e = w.st.weapon(w.st.actor(a)->weapon[0]);
        Vector3 sh = part(w, a, P_UARM_R)->x.apply({0, .14f, 0});
        s.peak = std::max(s.peak, tipSpeed(*e)); s.reach = std::max(s.reach, length(e->x.pos - sh));
        s.slip = std::max(s.slip, length(e->x.pos - part(w, a, P_HAND_R)->x.pos)); s.spin = std::max(s.spin, length(e->angVel));
    });
    return s;
}
static void crawl(bool both) {
    SimWorld w; w.loadArena(0, 1);
    uint16_t a = spawn(w, {0, .02f, -3}, 0, 2);
    w.st.actor(a)->player = 0;
    Vector3 from{}; float tip = 0, high = 0;
    run(w, 6, [&](float t) {
        int k = (int)(t / SIM_DT + .5f);
        if (k == 60) w.splitPiece(part(w, a, P_THIGH_L)->id, {0, 1, 0}, 0);
        if (k == 60 && both) w.splitPiece(part(w, a, P_THIGH_R)->id, {0, 1, 0}, 0);
        Actor* x = w.st.actor(a); x->blood = 1;
        Intent in; if (t > .5f) in.move.y = 1;
        in.blade = {sinf(t * 9), 0}; w.setIntent(a, in);
        if (k == 360) from = x->pos;
        if (t > 3) { high = std::max(high, part(w, a, P_CHEST)->x.pos.y); if (auto* e = w.st.weapon(x->weapon[0])) tip = std::max(tip, tipSpeed(*e)); }
    });
    float d = length(w.st.actor(a)->pos - from);
    printf("crawling without %s\n", both ? "legs" : "left leg");
    check(w.st.actor(a)->alive && d > .7f && d < 5, "drags itself along (m in 3 s)", d);
    check(high < .65f, "stays on the ground (chest height)", high);
    check(tip > 3, "still swings low (m/s)", tip);
}

int main() {
    standing(1, 0, 1.8f); standing(2, 50, 1.8f); standing(0, 0, 1.6f); standing(55, 0, 2.3f);

    printf("swings\n");
    struct { int id; float lo, hi; } T[] = {{4, 13, 27}, {2, 13, 26}, {1, 13, 27}, {13, 13, 26}, {17, 10, 24}, {23, 9, 22}, {20, 9, 24}, {36, 9, 26}, {27, 7, 15}, {55, 5, 12}, {30, 8, 24}};
    float dagger = 0, hammer = 0;
    for (auto& x : T) {
        Swing n = swingOf(x.id, false), p = swingOf(x.id, true);
        printf("%-24s tip %5.1f m/s  power %5.1f  reach %.2f  slip %.3f  spin %.0f\n", weaponDef(x.id).name, n.peak, p.peak, n.reach, n.slip, n.spin);
        check(n.peak > x.lo && n.peak < x.hi, "tip speed in range", n.peak);
        check(p.peak > n.peak * .98f, "power grip is faster", p.peak);
        check(std::max(n.reach, p.reach) < .82f, "grip within arm's reach (m)", std::max(n.reach, p.reach));
        check(n.slip < .115f, "hand stays on the grip (m)", n.slip);
        check(p.spin < 45, "no wild spinning (rad/s)", p.spin);
        if (x.id == 4) dagger = n.peak / .46f; if (x.id == 27) hammer = n.peak / .98f;
    }
    check(dagger > 1.6f * hammer, "a dagger turns far quicker than a sledgehammer", dagger / hammer);

    crawl(false); crawl(true);

    {
        printf("knockdown\n");
        SimWorld w; w.loadArena(0, 1); uint16_t a = spawn(w, {0, .02f, 0}, 0, 1);
        float low = 9, back = 99;
        run(w, 5, [&](float t) {
            int k = (int)(t / SIM_DT + .5f);
            if (k == 60) { w.knockdown(a, 1); w.impulse(part(w, a, P_CHEST)->id, part(w, a, P_CHEST)->x.pos, {0, 0, -70}); }
            float y = part(w, a, P_HEAD)->x.pos.y; low = std::min(low, y); if (t > 1.5f && y > 1.45f) back = std::min(back, t);
        });
        check(low < .45f, "falls (head height)", low); check(back < 3.6f, "back on his feet (s)", back);
        check(w.st.actor(a)->weapon[0] && length(w.st.weapon(w.st.actor(a)->weapon[0])->x.pos - part(w, a, P_HAND_R)->x.pos) < .08f, "kept the weapon");
    }
    {
        printf("severed hand\n");
        SimWorld w; w.loadArena(0, 1); uint16_t a = spawn(w, {0, .02f, 0}, 0, 2); uint32_t hand = 0, sword = w.st.actor(a)->weapon[0];
        run(w, 2.5f, [&](float t) {
            if (fabsf(t - .5f) < .002f) { hand = w.st.actor(a)->piece[P_HAND_R]; w.splitPiece(w.st.actor(a)->piece[P_LARM_R], {0, 1, 0}, 0); }
            w.st.actor(a)->blood = 1;
        });
        float d = length(w.st.weapon(sword)->x.pos - w.st.piece(hand)->x.pos);
        check(!w.st.actor(a)->weapon[0] && d < .1f, "lost hand still grips the sword (m)", d);
        for (int k = 0; k < 40; k++) { Intent in; in.yaw = w.st.actor(a)->yaw; w.st.actor(a)->blood = 1; Vector3 e = w.st.weapon(sword)->x.pos - w.st.actor(a)->pos; in.yaw = atan2f(e.x, e.z); if (length(e) > .9f) in.move.y = 1; if (k % 2 && length(e) < 1.6f) in.buttons = B_INTERACT; for (int q = 0; q < 12; q++) { w.setIntent(a, in); w.step(); } }
        check(w.st.actor(a)->weapon[1] == sword, "picks it up with the other hand");
    }
    {
        printf("bow\n");
        SimWorld w; w.loadArena(0, 1); uint16_t a = spawn(w, {0, .02f, -8}, 0, 42); w.st.actor(a)->player = 0; w.st.run.players[0].arrows = 5;
        Vector3 look = normalize(yawForward(.1f) * cosf(-.02f) + Vector3{0, sinf(-.02f), 0}); float miss = 9, speed = 0;
        run(w, 4, [&](float t) {
            Intent in; in.yaw = .1f; in.pitch = -.02f; if (t > .5f && t < 2.6f) in.buttons = B_ATTACK; w.setIntent(a, in);
            Vector3 eye = cameraPivot(w.st.actor(a)->pos, 1.8f, .1f);
            if (!w.st.projectiles.empty()) { auto& p = w.st.projectiles[0]; if (length(p.vel) > 1) speed = std::max(speed, length(p.vel)); Vector3 e = p.x.pos - eye; if (dot(e, look) > 12) miss = std::min(miss, length(e - look * dot(e, look))); }
        });
        check(w.st.run.players[0].arrows == 4, "one arrow spent", (float)w.st.run.players[0].arrows);
        check(speed > 45, "full draw speed (m/s)", speed); check(miss < .45f, "flies at the crosshair (m off)", miss);
    }
    for (int shield = 0; shield < 2; shield++) {
        printf(shield ? "shield\n" : "clash\n");
        SimWorld w; w.loadArena(0, 1); uint16_t a = spawn(w, {0, .02f, 0}, 0, 1), b = spawn(w, {0, .02f, 1.45f}, PI, 2, shield ? 50 : 0, TEAM_ENEMIES);
        run(w, shield ? .95f : 3.f, [&](float t) {
            float c = fmodf(t, 1.f); Intent in; in.blade = {c < .5f ? 1.f : std::max(-1.f, 1 - (c - .5f) / .06f), .1f}; w.setIntent(a, in);
            in.yaw = PI; if (shield) in.blade = {}, in.buttons = B_BLOCK; w.setIntent(b, in);
        });
        int n = count(w, shield ? EV_BLOCK : EV_CLASH); check(n >= 1 && n < 60, "steel meets steel (events)", (float)n);
        if (shield) check(!count(w, EV_DISMEMBER), "nothing was cut off behind the shield", (float)count(w, EV_DISMEMBER));
    }
    {
        printf("crowd\n");
        SimWorld w; w.loadArena(0, 1); std::vector<uint16_t> ids;
        for (int k = 0; k < 12; k++) { float t = k * 2 * PI / 12; ids.push_back(spawn(w, {sinf(t) * 4, .02f, cosf(t) * 4}, t + PI, k % 3 ? 2 : 1, k % 4 == 1 ? 50 : 0, k % 2 ? TEAM_ENEMIES : TEAM_PLAYERS)); }
        double best = 1e9; bool sane = true;
        for (int s = 0; s < 16; s++) {
            auto t0 = std::chrono::steady_clock::now();
            for (int q = 0; q < 60; q++) {
                float t = (float)w.st.time;
                for (int k = 0; k < 12; k++) if (Actor* x = w.st.actor(ids[k])) { Intent in; in.yaw = atan2f(-x->pos.x, -x->pos.z); in.move.y = length(x->pos) > 2.5f; in.blade = {sinf(t * 6 + k), .3f * cosf(t * 3)}; w.setIntent(ids[k], in); x->blood = 1; }
                w.step();
            }
            int up = 0; for (auto& x : w.st.actors) up += x.alive;
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 60;
            if (up >= 8) best = std::min(best, ms);
            for (auto& p : w.st.pieces) if (!(fabsf(p.x.pos.x) < 30 && fabsf(p.x.pos.y) < 20 && length(p.vel) < 60)) printf("  piece %u part %d attached %d alive %d at %.1f %.1f %.1f v %.0f vol %g t=%.2f\n", p.id, p.part, p.attached, w.st.actor(p.actor)->alive, p.x.pos.x, p.x.pos.y, p.x.pos.z, length(p.vel), p.flesh->volume(), w.st.time);
            for (auto& p : w.st.pieces) sane &= fabsf(p.x.pos.x) < 30 && fabsf(p.x.pos.y) < 20 && length(p.vel) < 60;
            w.st.events.clear();
        }
        check(best < 2, "12 fighters (ms per tick)", (float)best); check(sane, "nothing explodes");
        for (auto id : ids) if (Actor* x = w.st.actor(id); x && x->alive) { x->alive = false; w.setLimp(id); }
        run(w, 7, [](float) {});
        float fast = 0; int moving = 0; for (auto& p : w.st.pieces) { fast = std::max(fast, length(p.vel)); moving += length(p.vel) > .05f; }
        check(moving < 6, "the dead lie still (bodies moving)", (float)moving);
        check(w.st.pieces.size() <= 275, "remains within budget", (float)w.st.pieces.size());
    }
    printf(fails ? "%d FAILED\n" : "all good\n", fails);
    return fails != 0;
}
