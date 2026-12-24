// Two bots play whole runs through the director with an executioner's thumb on the scale: enemies lose their heads on schedule.
#include <chrono>
#include <cstdio>
#include <cstring>
#include "rogue/autoplay.h"
#include "rogue/director_impl.h"
#include "rogue/meta.h"
#include "sim/host.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s: ", #c); printf(__VA_ARGS__); printf("\n"); } } while (0)

struct Stats { int waves = 0, bosses = 0, clears = 0, victories = 0, gameOvers = 0, revives = 0, downs = 0, deaths = 0, phases = 0; size_t maxPieces = 0, maxActors = 0, maxWeapons = 0, maxLiving = 0; };

struct Game {
    Host h; Stats s; int k = 0; Rng rng{5}; int speed = 6; bool god = true, killer = true; RunPhase last = RP_LOBBY; size_t seen = 0;
    explicit Game(uint32_t seed, int players) : h(seed) { for (int p = 0; p < players; p++) h.join(p, p ? "Åse" : "Bjørn"); }
    GameState& st() { return h.state(); }
    RunState& run() { return h.state().run; }
    PlayerSlot& pl(int p) { return run().players[p]; }
    void tick(bool menus = true) {
        k++;
        if (menus && k % 20 == 0) for (int p = 0; p < MAX_PLAYERS; p++) for (auto& c : autoMeta(st(), p)) h.meta(p, c);
        if (god) for (int p = 0; p < MAX_PLAYERS; p++) if (Actor* a = st().actor(pl(p).actor)) if (a->alive) a->blood = std::max(a->blood, .7f);
        if (killer && run().phase == RP_FIGHT && k % 12 == 0) {
            int slot = rng.i(2) && pl(1).actor ? 1 : 0;
            for (auto& a : st().actors) if (a.alive && a.team == TEAM_ENEMIES && a.piece[P_HEAD] && rng.chance(.5f)) {
                h.sim.actorSim(a.id)->lastHitBy = pl(slot).actor;
                uint32_t head = a.piece[P_HEAD], arm = a.piece[P_LARM_L]; uint16_t id = a.id;
                if (arm) h.sim.splitPiece(arm, {0, 1, 0}, 0);
                h.sim.splitPiece(head, {0, 1, 0}, .02f);
                if (Actor* v = st().actor(id)) v->blood = 0;
                break;
            }
        }
        for (int p = 0; p < MAX_PLAYERS; p++) { Intent in; in.blade = {sinf(k * .1f), 0}; h.input(p, in); }
        // the run's clock goes faster than the physics so the test stays short
        h.dir.step(h.sim, SIM_DT * speed); aiStep(*h.ai, h.sim, SIM_DT); h.sim.step(); h.dir.observe(h.sim);
        for (; seen < st().events.size(); seen++) {
            const Event& e = st().events[seen];
            s.waves += e.type == EV_WAVE_START; s.bosses += e.type == EV_BOSS_INTRO; s.clears += e.type == EV_WAVE_CLEAR; s.victories += e.type == EV_VICTORY;
            s.gameOvers += e.type == EV_GAME_OVER; s.revives += e.type == EV_REVIVE; s.downs += e.type == EV_PLAYER_DOWN; s.deaths += e.type == EV_DEATH;
        }
        if (k % 2 == 0) { st().events.clear(); seen = 0; }     // like the app: several ticks per frame
        s.phases |= 1 << run().phase;
        size_t living = 0; for (auto& a : st().actors) living += a.alive;
        s.maxLiving = std::max(s.maxLiving, living); s.maxPieces = std::max(s.maxPieces, st().pieces.size()); s.maxActors = std::max(s.maxActors, st().actors.size()); s.maxWeapons = std::max(s.maxWeapons, st().weapons.size());
        if (run().phase != last) { last = run().phase; CHECK(run().banner[0] || last == RP_LOBBY, "silent phase %d", last); }
    }
    bool until(RunPhase p, int limit = 20000) { for (int t = 0; t < limit; t++) { if (run().phase == p) return true; tick(); } return false; }
};

static void fullRun() {
    Game g(11, 2);
    auto& r = g.run();
    CHECK(r.phase == RP_LOBBY && r.seed == 11, "lobby");
    CHECK(g.pl(0).actor && g.pl(0).weapons[0] == 1, "spawned with the class weapon");
    for (int t = 0; t < 40; t++) g.tick(false);
    CHECK(g.st().actor(g.pl(0).actor)->weapon[0], "weapon in hand");
    MetaCommand c; c.type = MC_SET_CLASS; c.a = 1; g.h.meta(1, c);
    for (int t = 0; t < 60; t++) g.tick(false);
    CHECK(g.pl(1).weapons[0] == 7 && g.pl(1).weapons[1] == 50, "class kit");
    Actor* a = g.st().actor(g.pl(1).actor);
    CHECK(a->weapon[0] && a->weapon[1] && weaponDef(g.st().weapon(a->weapon[1])->def).cls == WC_SHIELD, "sword and shield");
    int dummies = 0; for (auto& x : g.st().actors) dummies += x.team == TEAM_ENEMIES && x.alive;
    CHECK(dummies == 2, "one practice dummy each, got %d", dummies);

    int lastWave = 0, first = 0, tenth = 0, bossWaves = 0;
    int lastArena = -1;
    auto t0 = std::chrono::steady_clock::now();
    for (int t = 0; t < 120000 && r.wave < 17; t++) {
        g.tick();
        if (r.phase == RP_FIGHT && r.wave != lastWave) {
            lastWave = r.wave;
            if (r.wave == 1) first = r.enemiesLeft;
            if (r.wave > 10 && r.wave < 15) tenth = std::max(tenth, r.enemiesLeft);
            CHECK(r.act == (r.wave - 1) / 5 + 1, "act %d in wave %d", r.act, r.wave);
            CHECK(r.act % 3 != 0 || r.arena == 5, "the king belongs in his hall");
            CHECK(r.wave % 5 == 1 || r.arena == lastArena, "arena changed in the middle of an act");
            lastArena = r.arena;
            printf("wave %2d act %d enemies %2d  gold %d/%d  relics %zu/%zu  pieces %zu weapons %zu  %s\n", r.wave, r.act, r.enemiesLeft, g.pl(0).gold, g.pl(1).gold, g.pl(0).relics.size(), g.pl(1).relics.size(),
                g.st().pieces.size(), g.st().weapons.size(), std::string(r.banner).substr(0, std::string(r.banner).find('\n')).c_str());
        }
        bossWaves += r.bossActor != 0;
    }
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    printf("%d ticks, %.2f ms each; max living %zu actors %zu pieces %zu weapons %zu; deaths %d\n", g.k, ms / g.k, g.s.maxLiving, g.s.maxActors, g.s.maxPieces, g.s.maxWeapons, g.s.deaths);
    CHECK(r.wave >= 17, "only reached wave %d", r.wave);
    CHECK(tenth > first, "no scaling %d %d", first, tenth);
    CHECK(g.s.bosses >= 3 && bossWaves, "bosses %d", g.s.bosses);
    CHECK(g.s.victories == 1, "victories %d", g.s.victories);
    CHECK(g.s.waves == r.wave && g.s.clears >= r.wave - 1, "events %d %d", g.s.waves, g.s.clears);
    CHECK((g.s.phases & 0b110111) == 0b100111 || (g.s.phases & (1 << RP_REWARD)), "phases %x", g.s.phases);
    CHECK(g.s.maxLiving <= 18 && g.s.maxActors < 60 && g.s.maxPieces < 900 && g.s.maxWeapons < 60, "unbounded growth");
    CHECK(g.pl(0).kills + g.pl(1).kills > 100, "kills %d", g.pl(0).kills + g.pl(1).kills);
    CHECK(g.pl(0).dismembers > 20 && g.pl(0).relics.size() > 5, "dismembers %d", g.pl(0).dismembers);
    CHECK(profile().bestWave >= 16, "profile");
}

static void downAndOut() {
    Game g(3, 2);
    g.god = false; g.killer = false;
    auto& r = g.run();
    CHECK(g.until(RP_FIGHT), "start");
    for (int t = 0; t < 100; t++) g.tick();
    // bleed one out next to the other
    auto hurt = [&](int p) { Actor* a = g.st().actor(g.pl(p).actor); a->blood = 0; };
    g.h.sim.splitPiece(g.st().actor(g.pl(0).actor)->piece[P_LARM_L], {0, 1, 0}, 0);
    hurt(0);
    for (int t = 0; t < 4; t++) g.tick();
    CHECK(g.s.downs == 1 && (g.st().actor(g.pl(0).actor)->status & ST_DOWN), "down %d", g.s.downs);
    CHECK(r.phase == RP_FIGHT, "one is still standing");
    for (int t = 0; t < 400 && !g.s.revives; t++) {
        g.h.dir.im->queue.assign(1, {AK_PEASANT, false}); g.h.dir.im->spawnT = 1e6f;      // the wave has to wait for us
        for (auto& a : g.st().actors) if (a.team == TEAM_ENEMIES) a.blood = 0;
        g.tick();
        Actor* d = g.st().actor(g.pl(0).actor); Actor* m = g.st().actor(g.pl(1).actor);
        if (!d || !m) break;
        m->blood = 1;
        if (r.phase != RP_FIGHT) break;
        if (length(d->pos - m->pos) < 1.9f) { Intent in; in.buttons = B_INTERACT; g.h.input(1, in); g.h.dir.step(g.h.sim, SIM_DT * 12); }
        else { Vector3 v = d->pos - m->pos; Intent in; in.yaw = atan2f(v.x, v.z); in.move = {0, 1}; g.h.input(1, in); g.h.sim.step(); g.h.dir.observe(g.h.sim); }
    }
    CHECK(g.s.revives == 1 && r.phase == RP_FIGHT, "revive");
    g.h.dir.im->spawnT = 0;
    Actor* a = g.st().actor(g.pl(0).actor);
    CHECK(a && a->alive && !a->piece[P_HAND_L], "revived without the hand he lost");
    for (int t = 0; t < 4000 && r.wave < 2; t++) { for (auto& e : g.st().actors) if (e.team == TEAM_ENEMIES) e.blood = 0; g.tick(); }
    CHECK(r.wave == 2, "next wave");
    for (int t = 0; t < 60; t++) g.tick();
    hurt(0); hurt(1);
    CHECK(g.until(RP_GAMEOVER, 3000), "game over when all are down");
    CHECK(g.s.gameOvers == 1, "%d", g.s.gameOvers);
    MetaCommand c; c.type = MC_RESTART; g.h.meta(0, c);
    CHECK(r.phase == RP_LOBBY && r.wave == 0 && g.pl(1).connected && g.pl(1).actor && !strcmp(g.pl(1).name, "Åse") && r.seed != 3, "restart");
    CHECK(g.until(RP_FIGHT) && r.wave == 1, "second run");
}

static void alone() {
    Game g(8, 1);
    g.god = false; g.killer = false;
    CHECK(g.until(RP_FIGHT), "start");
    for (int t = 0; t < 30; t++) g.tick();
    for (int round = 1; round <= 2; round++) {
        g.st().actor(g.pl(0).actor)->blood = 0;
        for (int t = 0; t < 80 && g.s.revives < round; t++) g.tick();
        CHECK(g.s.revives == round, "second wind %d of two", round);
        CHECK(g.run().phase == RP_FIGHT && g.st().actor(g.pl(0).actor)->blood > .6f, "on his feet again");
    }
    g.st().actor(g.pl(0).actor)->blood = 0;
    CHECK(g.until(RP_GAMEOVER, 200) && g.s.revives == 2, "the third time is the last");
}

static void shopAndSlots() {
    Game g(21, 1);
    auto& r = g.run(); auto& p = g.pl(0);
    CHECK(g.until(RP_REWARD), "reward");
    for (int t = 0; t < 5; t++) g.tick(false);
    CHECK(p.offers.size() == 3 && p.offers[0].kind == IK_WEAPON && p.offers[1].kind == IK_ARMOR && p.offers[2].kind == IK_RELIC && !p.offers[0].cost, "offers");
    uint16_t def = p.offers[0].item;
    auto cmd = [&](MetaType t, int a = 0, int b = 0) { MetaCommand c; c.type = t; c.a = (int16_t)a; c.b = (int16_t)b; g.h.meta(0, c); };
    cmd(MC_TAKE_OFFER, 0);
    CHECK(p.offers.empty() && p.ready, "picked");
    bool have = false; for (auto d : p.weapons) have |= d == def;
    CHECK(have, "new weapon carried");
    for (int t = 0; t < 3; t++) g.tick(false);
    CHECK(r.phase == RP_INTERMISSION && p.offers.size() >= 7, "shop %zu", p.offers.size());
    p.gold = 1000;
    Offer o = p.offers[2];
    cmd(MC_TAKE_OFFER, 2);
    CHECK(p.gold == 1000 - o.cost && p.offers[2].taken, "bought armour");
    for (int k = 0; k < PART_COUNT; k++) if (armorDef(o.item).parts >> k & 1) CHECK(p.armor[k] == o.item, "worn");
    int gold = p.gold, cost = p.rerollCost; size_t n = p.offers.size();
    cmd(MC_REROLL);
    CHECK(p.gold == gold - cost && p.rerollCost > cost && p.offers.size() == n, "reroll");
    p.gold = 0; Offer q = p.offers[0]; cmd(MC_TAKE_OFFER, 0);
    CHECK(!p.offers[0].taken && q.cost > 0, "no credit");
    // a lost arm can be bought back
    p.gold = 500;
    g.h.sim.splitPiece(g.st().actor(p.actor)->piece[P_UARM_R], {0, 1, 0}, 0);
    for (int t = 0; t < 60; t++) g.tick(false);
    CHECK(!g.st().actor(p.actor)->piece[P_HAND_R] && g.st().actor(p.actor)->weapon[1], "fights on with the left");
    p.offers.push_back({IK_LIMB, 0, 40, false});
    cmd(MC_TAKE_OFFER, (int)p.offers.size() - 1);
    CHECK(g.st().actor(p.actor)->piece[P_HAND_R] && p.gold == 460, "new arm");
    // slots
    for (auto& d : p.weapons) d = 0;
    p.weapons[0] = 1; p.weapons[1] = 2; p.weapons[2] = 50; p.activeSlot = 0;
    for (int t = 0; t < 30; t++) g.tick(false);
    Actor* a = g.st().actor(p.actor);
    auto held = [&](int h) { auto* e = g.st().weapon(g.st().actor(p.actor)->weapon[h]); return e ? (int)e->def : 0; };
    CHECK(held(0) == 1 && held(1) == 0, "two-hander: %d %d", held(0), held(1));
    cmd(MC_EQUIP, 1);
    for (int t = 0; t < 30; t++) g.tick(false);
    CHECK(held(0) == 2 && held(1) == 50, "one-hander and shield: %d %d", held(0), held(1));
    Intent in; in.buttons = B_DROP; g.h.input(0, in); g.h.dir.step(g.h.sim, SIM_DT); g.h.sim.step();
    for (int t = 0; t < 30; t++) g.tick(false);
    CHECK(p.weapons[1] == 0, "dropped");
    // every relic can be owned through a wave without breaking the simulation
    for (int k = 1; k < RL_COUNT; k++) p.relics.push_back((uint16_t)k);
    p.weapons[1] = 41; p.arrows = 5;
    p.ready = true;
    for (int w = 0; w < 2; w++) { CHECK(g.until(RP_FIGHT), "fight with everything"); CHECK(g.until(RP_REWARD, 40000), "won with everything"); }
    a = g.st().actor(p.actor);
    bool sane = a != nullptr;
    for (auto& x : g.st().pieces) sane &= fabsf(x.x.pos.x) < 200 && fabsf(x.x.pos.y) < 200;
    CHECK(sane, "all relics");
}

int main() {
    shopAndSlots();
    downAndOut();
    alone();
    fullRun();
    printf("%d failures\n", fails);
    return fails != 0;
}
