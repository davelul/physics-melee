// Headless checks of the enemy AI and the player bot in the real simulation.
#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include "sim/ai.h"
#include "sim/bot.h"
#include "sim/host.h"

static int failures = 0, argc_v = 0;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("  FAIL " __VA_ARGS__); printf("\n"); } } while (0)

static const char* KN[AK_COUNT] = {"player", "peasant", "raider", "swordsman", "archer", "knight", "brute", "fanatic", "shieldb.", "butcher", "twinblade", "king"};
static uint16_t firstOf(WeaponClass c) { for (auto& d : weaponDefs()) if (d.id && d.cls == c) return d.id; return 0; }

struct Rig {
    SimWorld w; AiPtr ai; Rng rng;
    std::map<uint32_t, uint16_t> owner;     // weapon -> last holder, for hit credit
    std::map<uint16_t, int> hits, kills;
    std::map<uint16_t, float> drawT;
    int clashes = 0; double aiMs = 0; int ticks = 0; bool bowShim = false;
    explicit Rig(uint32_t seed) : ai(makeAi(seed)), rng(seed) { w.loadArena(0, seed); w.st.run.seed = seed; w.st.run.phase = RP_FIGHT; }
    uint16_t spawn(ActorKind k, Team t, Vector3 p, float yaw, int weapon = -1) {
        const EnemyDef& e = enemyDef(k);
        BodyDef b{k, rng.next() % 50 + 1, e.kind == k ? e.height : 1.8f, e.kind == k ? e.bulk : 1.f, 0};
        uint16_t armor[PART_COUNT]{};
        for (uint16_t a : e.armors) if (rng.chance(e.armorChance)) for (int q = 0; q < PART_COUNT; q++) if (armorDef(a).parts >> q & 1) armor[q] = a;
        uint16_t id = w.spawnActor(b, t, p, yaw, armor);
        if (e.kind == k) { w.actorSim(id)->moveSpeed = e.moveSpeed; w.actorSim(id)->weaponForce = e.strength; }
        uint16_t def = weapon >= 0 ? (uint16_t)weapon : e.weapons.empty() ? 2 : e.weapons[rng.i((int)e.weapons.size())];
        if (def) w.equip(id, w.spawnWeapon(def, {p, {0, 0, 0, 1}}), 0);
        if (weapon < 0 && !e.offhand.empty() && !weaponDef(def).twoHanded) w.equip(id, w.spawnWeapon(e.offhand[rng.i((int)e.offhand.size())], {p, {0, 0, 0, 1}}), 1);
        return id;
    }
    void step() {
        auto t0 = std::chrono::steady_clock::now();
        aiStep(*ai, w, SIM_DT);
        aiMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); ticks++;
        // The foundation cannot draw bows yet; stand in for it until the real thing moves Actor::draw.
        if (bowShim) for (auto& a : w.st.actors) {
            const WeaponEntity* e = w.st.weapon(a.weapon[0]); if (!e || weaponDef(e->def).projSpeed <= 0) continue;
            const WeaponDef& d = weaponDef(e->def); const Intent& in = w.actorSim(a.id)->intent;
            float& t = drawT[a.id];
            if (in.buttons & B_ATTACK) { t += SIM_DT; a.draw = saturate(t / std::max(.2f, d.drawTime)); }
            else if (t > 0) {
                Vector3 dir = yawForward(a.yaw) * cosf(in.pitch) + Vector3{0, sinf(in.pitch), 0};
                w.spawnProjectile(e->def, a.id, e->x.pos + dir * .6f, dir * d.projSpeed * a.draw); t = 0; a.draw = 0;
            }
        }
        w.step();
        for (auto& e : w.st.weapons) if (e.holder) owner[e.id] = e.holder;
        for (auto& e : w.st.events) {
            if (e.type == EV_CUT || e.type == EV_STAB || e.type == EV_CRUSH) hits[owner[e.b]]++;
            if (e.type == EV_CLASH || e.type == EV_BLOCK) clashes++;
            if (e.type == EV_DEATH) kills[(uint16_t)e.b]++;
        }
        w.st.events.clear();
    }
};

// Swings at a dummy that stands still: does the blade really go where it was aimed?
static void accuracy() {
    printf("== aim\n");
    for (int wi : {1, 2}) {
        float sum = 0, worst = 0; int n = 0, close = 0;
        for (int trial = 0; trial < 12; trial++) {
            Rig r(trial + 1);
            uint16_t a = r.spawn(AK_SWORDSMAN, TEAM_ENEMIES, {0, .05f, 0}, 0, wi), b = r.spawn(AK_PEASANT, TEAM_PLAYERS, {0, .05f, 1.15f}, PI, 0);
            Swinger s; SwingReq q; q.kind = (SwingKind)(trial % 8); static const PartId parts[] = {P_HEAD, P_CHEST, P_LARM_R, P_THIGH_L, P_BELLY};
            q.part = parts[trial % 5];
            for (int k = 0; k < 260 && (k < 30 || s.active()); k++) {
                if (k == 20) s.start(q);
                const Actor &A = *r.w.st.actor(a), &B = *r.w.st.actor(b);
                Intent in; in.yaw = 0; Vector3 p = partPos(r.w.st, B, q.part);
                in.pitch = atan2f(p.y - 1.45f, 1.15f);
                s.step(r.w.st, A, &B, {.3f, .1f}, SIM_DT, in);
                r.w.setIntent(a, in); r.w.step(); r.w.st.events.clear();
            }
            if (argc_v) printf("   %d part %d miss %.2f range %.2f\n", trial % 8, q.part, s.lastMiss, s.rangeBias);
            if (s.strikes) { sum += s.lastMiss; worst = std::max(worst, s.lastMiss); n++; close += s.lastMiss < .16f; }
        }
        printf("  %-12s strikes %d  mean miss %.3f m  worst %.3f  within 16 cm: %d\n", weaponDef(wi).name, n, sum / std::max(1, n), worst, close);
        CHECK(n == 12 && close >= 8, "blade does not reach the aimed part");
    }
}

struct DuelResult { int a = 0, b = 0, draw = 0, hitsA = 0, hitsB = 0, strikes = 0, clashes = 0; float firstStrike = 0, dur = 0; };
static DuelResult duel(ActorKind ka, ActorKind kb, int n, float limit = 25) {
    DuelResult o;
    for (int k = 0; k < n; k++) {
        Rig r(k * 7 + 3); r.bowShim = true;
        uint16_t a = r.spawn(ka, TEAM_ENEMIES, {0, .05f, -3.5f}, 0), b = r.spawn(kb, TEAM_PLAYERS, {0, .05f, 3.5f}, PI);
        float first = limit; int t = 0, sa = 0, sb = 0;
        for (; t < limit * 120; t++) {
            r.step();
            AiInfo i;
            if (aiInfo(*r.ai, a, i)) sa = i.strikes; if (aiInfo(*r.ai, b, i)) sb = i.strikes;
            if (sa + sb && first == limit) first = t / 120.f;
            if (!r.w.st.actor(a)->alive || !r.w.st.actor(b)->alive) break;
        }
        bool A = r.w.st.actor(a)->alive, B = r.w.st.actor(b)->alive;
        (A == B ? o.draw : A ? o.a : o.b)++;
        o.hitsA += r.hits[a]; o.hitsB += r.hits[b]; o.strikes += sa + sb; o.clashes += r.clashes;
        o.firstStrike += first / n; o.dur += t / 120.f / n;
    }
    printf("  %-10s %d - %d %-10s draw %d | hits %d/%d strikes %d clashes %d | first strike %.1fs, length %.1fs\n", KN[ka], o.a, o.b, KN[kb], o.draw, o.hitsA, o.hitsB, o.strikes, o.clashes, o.firstStrike, o.dur);
    return o;
}

int main(int argc, char** argv) {
    argc_v = argc > 1; bool longRun = argc > 1 && !strcmp(argv[1], "long");
    accuracy();
    printf("== duels\n");
    int n = longRun ? 10 : 3;
    duel(AK_SWORDSMAN, AK_PEASANT, n); duel(AK_KNIGHT, AK_RAIDER, n); duel(AK_FANATIC, AK_SWORDSMAN, n); duel(AK_BRUTE, AK_SWORDSMAN, n);
    if (longRun) { duel(AK_KNIGHT, AK_PEASANT, n); duel(AK_ARCHER, AK_PEASANT, n); duel(AK_SHIELDBEARER, AK_RAIDER, n); duel(AK_BOSS_BUTCHER, AK_KNIGHT, n); duel(AK_BOSS_TWINBLADE, AK_KNIGHT, n); duel(AK_BOSS_KING, AK_KNIGHT, n); }
    return failures != 0;
}
