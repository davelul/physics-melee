#include "rogue/director.h"
#include <cstring>
// SKELETON: players spawn at once, endless waves of peasants.
struct Director::Impl { Rng rng; float respawn = 0; };
Director::Director(uint32_t seed) : im(new Impl{Rng(seed)}) {}
Director::~Director() = default;
void Director::playerJoin(SimWorld& w, int s, const char* name) {
    auto& p = w.st.run.players[s];
    p.connected = true; strncpy(p.name, name, sizeof p.name - 1);
}
void Director::playerLeave(SimWorld& w, int s) { auto& p = w.st.run.players[s]; if (p.actor) w.removeActor(p.actor); p = {}; }
void Director::meta(SimWorld& w, int s, const MetaCommand& c) { if (c.type == MC_READY) w.st.run.players[s].ready = true; }
void Director::step(SimWorld& w, float dt) {
    auto& r = w.st.run;
    r.phase = RP_FIGHT;
    for (int s = 0; s < MAX_PLAYERS; s++) {
        auto& p = r.players[s];
        if (!p.connected || p.actor) continue;
        BodyDef b; b.seed = 100 + s;
        p.actor = w.spawnActor(b, TEAM_PLAYERS, w.arena()->playerSpawns[s], 0, p.armor);
        Actor* a = w.st.actor(p.actor); a->player = (int8_t)s; strncpy(a->name, p.name, sizeof a->name - 1);
        w.equip(p.actor, w.spawnWeapon(p.startWeapon, {a->pos, {0, 0, 0, 1}}), 0);
    }
    int alive = 0;
    for (auto& a : w.st.actors) alive += a.alive && a.team == TEAM_ENEMIES;
    r.enemiesLeft = alive;
    if (alive == 0 && (im->respawn -= dt) < 0) {
        im->respawn = 3; r.wave++;
        for (int k = 0; k < std::min(1 + r.wave, 8); k++) {
            const EnemyDef& e = enemyDefs()[im->rng.i((int)enemyDefs().size())];
            BodyDef b{e.kind, im->rng.next(), e.height, e.bulk, 0};
            auto& sp = w.arena()->enemySpawns;
            uint16_t id = w.spawnActor(b, TEAM_ENEMIES, sp[k % sp.size()], PI, nullptr);
            w.actorSim(id)->moveSpeed = e.moveSpeed;
            w.equip(id, w.spawnWeapon(e.weapons[0], {}), 0);
        }
    }
}
