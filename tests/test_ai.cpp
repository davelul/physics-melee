// Headless checks of the enemy AI and the player bot in the real simulation.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include "sim/ai.h"
#include "sim/bot.h"
#include "sim/host.h"

static int failures = 0, argc_v = 0;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("  FAIL " __VA_ARGS__); printf("\n"); } } while (0)

static const char* KN[AK_COUNT] = {"player", "peasant", "raider", "swordsman", "archer", "knight", "brute", "fanatic", "shieldb.", "butcher", "twinblade", "king"};
static uint16_t firstOf(WeaponClass c) { for (auto& d : weaponDefs()) if (d.id && d.cls == c) return d.id; return 0; }

static bool up(const GameState& st, uint16_t id) { const Actor* a = st.actor(id); return a && a->alive; }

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
            if (d.cls == WC_CROSSBOW) {
                t += SIM_DT; a.draw = saturate(t / d.drawTime);
                if (a.draw >= 1 && (in.buttons & B_ATTACK)) { Vector3 dir = yawForward(a.yaw) * cosf(in.pitch) + Vector3{0, sinf(in.pitch), 0}; w.spawnProjectile(e->def, a.id, e->x.pos + dir * .6f, dir * d.projSpeed); t = 0; }
            } else if (in.buttons & B_ATTACK) { t += SIM_DT; a.draw = saturate(t / std::max(.2f, d.drawTime)); }
            else if (t > 0) {
                Vector3 dir = yawForward(a.yaw) * cosf(in.pitch) + Vector3{0, sinf(in.pitch), 0};
                w.spawnProjectile(e->def, a.id, e->x.pos + dir * .6f, dir * d.projSpeed * a.draw); t = 0; a.draw = 0;
            }
        }
        w.step();
        for (auto& e : w.st.weapons) if (e.holder) owner[e.id] = e.holder;
        for (auto& e : w.st.events) {
            if (e.type == EV_CUT || e.type == EV_STAB || e.type == EV_CRUSH) hits[owner[e.b]]++;
            if (e.type == EV_KICK) hits[e.a]++;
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
        float sum = 0, worst = 0; int n = 0, close = 0, fell = 0;
        const int trials = argc_v ? 40 : 12;                   // 40 = every stroke at every part
        for (int trial = 0; trial < trials; trial++) {
            Rig r(trial + 1);
            uint16_t a = r.spawn(AK_SWORDSMAN, TEAM_ENEMIES, {0, .05f, 0}, 0, wi), b = 0;
            float range = strikeRange(r.w.st, *r.w.st.actor(a), 0); b = r.spawn(AK_PEASANT, TEAM_PLAYERS, {0, .05f, range}, PI, 0);
            Swinger s; SwingReq q; q.kind = (SwingKind)(trial % 8); static const PartId parts[] = {P_HEAD, P_CHEST, P_LARM_R, P_THIGH_L, P_BELLY};
            q.part = parts[trial % 5]; bool standing = true;
            for (int k = 0; k < 260 && (k < 30 || s.active()); k++) {
                if (k == 20) s.start(q);
                const Actor &A = *r.w.st.actor(a), &B = *r.w.st.actor(b);
                if (!s.strikes && (!B.alive || (B.status & (ST_KNOCKED | ST_DOWN)))) standing = false;
                Intent in; in.yaw = 0; Vector3 p = partPos(r.w.st, B, q.part);
                in.pitch = atan2f(p.y - 1.45f, range);
                s.step(r.w.st, A, &B, {.3f, .1f}, SIM_DT, in);
                r.w.setIntent(a, in); r.w.step(); r.w.st.events.clear();
            }
            if (argc_v) printf("   swing %d part %d miss %.2f gap %.2f range %.2f\n", trial % 8, q.part, s.lastMiss, s.lastGap, s.rangeBias);
            if (!standing) { fell++; continue; }               // the windup alone knocked it over: nothing left to aim at
            if (s.strikes) { sum += s.lastGap; worst = std::max(worst, s.lastGap); n++; close += s.lastGap < .04f; }
        }
        printf("  %-12s strikes %d  mean gap to the body %.3f m  worst %.3f  touched %d  fell early %d\n", weaponDef(wi).name, n, sum / std::max(1, n), worst, close, fell);
        CHECK(n + fell == trials && fell * 4 <= trials && close * 6 >= n * 5, "blade does not reach the target");
    }
}

static std::string dbg(Rig& r, uint16_t id) {
    const Actor& a = *r.w.st.actor(id); std::string s;
    const uint16_t b = r.w.actorSim(id)->intent.buttons;
    if (const WeaponEntity* e = r.w.st.weapon(a.weapon[0])) { char t[32]; snprintf(t, sizeof t, "v%.0f ", length(weaponPointVel(*e, weaponDef(e->def).length))); s += t; }
    if (b & B_BLOCK) s += "blk "; if (b & B_ATTACK) s += "pow "; if (b & B_THRUST) s += "thr "; if (b & B_KICK) s += "kick "; if (b & B_DODGE) s += "dodge ";
    if (a.status & ST_KNOCKED) s += "KNOCKED "; if (r.w.actorSim(id)->stumble > 0) s += "stumble ";
    return s;
}
struct DuelResult { int a = 0, b = 0, draw = 0, hitsA = 0, hitsB = 0, strikesA = 0, strikesB = 0, nA = 0, pA = 0, nB = 0, pB = 0, clashes = 0; float firstStrike = 0, dur = 0; };
static DuelResult duel(ActorKind ka, ActorKind kb, int n, float limit = 25, int seed = 0) {
    DuelResult o;
    for (int k = 0; k < n; k++) {
        Rig r(k * 7 + 3 + seed); r.bowShim = true;
        uint16_t a = r.spawn(ka, TEAM_ENEMIES, {0, .05f, -3.5f}, 0), b = r.spawn(kb, TEAM_PLAYERS, {0, .05f, 3.5f}, PI);
        if (argc_v > 1) printf("%s vs %s\n", weaponDef(r.w.st.weapon(r.w.st.actor(a)->weapon[0])->def).name, weaponDef(r.w.st.weapon(r.w.st.actor(b)->weapon[0])->def).name);
        float first = limit; int t = 0, sa = 0, sb = 0; AiInfo ia{}, ib{};
        for (; t < limit * 120; t++) {
            r.step();
            if (aiInfo(*r.ai, a, ia)) sa = ia.strikes;
            if (aiInfo(*r.ai, b, ib)) sb = ib.strikes;
            if (argc_v > 1 && t % 12 == 0) printf("   %.1f d %.2f | %s hp %.2f st %.2f sw %d miss %.2f %s| %s hp %.2f st %.2f sw %d miss %.2f %s\n", t / 120.f, length(r.w.st.actor(a)->pos - r.w.st.actor(b)->pos), ia.mode, r.w.st.actor(a)->hp, r.w.st.actor(a)->stamina, sa, ia.lastGap, dbg(r, a).c_str(), ib.mode, r.w.st.actor(b)->hp, r.w.st.actor(b)->stamina, sb, ib.lastGap, dbg(r, b).c_str());
            if (sa + sb && first == limit) first = t / 120.f;
            if (!up(r.w.st, a) || !up(r.w.st, b)) break;
        }
        bool A = up(r.w.st, a), B = up(r.w.st, b);
        (A == B ? o.draw : A ? o.a : o.b)++;
        o.hitsA += r.hits[a]; o.hitsB += r.hits[b]; o.strikesA += sa; o.strikesB += sb; o.nA += ia.noticed; o.pA += ia.parries; o.nB += ib.noticed; o.pB += ib.parries; o.clashes += r.clashes;
        o.firstStrike += first / n; o.dur += t / 120.f / n;
    }
    printf("  %-10s %d - %d %-10s draw %d | hits %d/%d strikes %d/%d parry %d of %d / %d of %d clashes %d | first strike %.1fs, length %.1fs\n", KN[ka], o.a, o.b, KN[kb], o.draw, o.hitsA, o.hitsB, o.strikesA, o.strikesB, o.pA, o.nA, o.pB, o.nB, o.clashes, o.firstStrike, o.dur);
    return o;
}


// A pack against bot players: turn taking, spacing, no wall humping, and the CPU budget.
static void pack(int players, std::initializer_list<ActorKind> kinds, uint32_t seed, float limit) {
    Rig r(seed); r.bowShim = true;
    std::vector<uint16_t> pl, en; std::vector<BotState> bots;
    for (int k = 0; k < players; k++) { uint16_t id = r.spawn(AK_PLAYER, TEAM_PLAYERS, {(k - (players - 1) * .5f) * 1.6f, .05f, -4}, 0, 1); r.w.st.actor(id)->player = (int8_t)k; pl.push_back(id); bots.emplace_back(seed * 9 + k, .8f); }
    int n = 0; for (ActorKind k : kinds) { float t = (n++ - (kinds.size() - 1) * .5f) * .28f; en.push_back(r.spawn(k, TEAM_ENEMIES, {sinf(t) * 10, .05f, cosf(t) * 10}, PI)); }
    int maxAttack = 0, ticks = 0, crowd = 0, outside = 0; float first = -1, stuckMax = 0; std::map<uint16_t, std::pair<Vector3, float>> still;
    double botMs = 0;
    for (; ticks < limit * 120; ticks++) {
        GameState& st = r.w.st;
        for (int k = 0; k < players; k++) if (Actor* a = st.actor(pl[k]); a && a->alive) {
            auto t0 = std::chrono::steady_clock::now();
            Intent in = botPlay(bots[k], st, pl[k], SIM_DT);
            botMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            r.w.setIntent(pl[k], in);
        }
        r.step();
        std::map<uint16_t, int> on; int alive = 0;
        for (uint16_t id : en) {
            Actor* a = st.actor(id); AiInfo i; if (!up(st, id) || !aiInfo(*r.ai, id, i)) continue;
            alive++; if (i.token) on[i.target]++;
            if (i.strikes && first < 0) first = ticks / 120.f;
            if (length(Vector3{a->pos.x, 0, a->pos.z}) > r.w.arena()->radius + .3f) outside++;
            auto& s = still[id];
            bool wants = Vector2Length(r.w.actorSim(id)->intent.move) > .4f && !(a->status & ST_KNOCKED);
            if (!wants || length(a->pos - s.first) > .25f) s = {a->pos, 0.f}; else s.second += SIM_DT;
            if (s.second > 2 && s.second < 2 + 1.5f * SIM_DT && argc_v) printf("   stuck: %s %s legs %d lost %x at %.1f %.1f move %.1f %.1f status %x target d %.1f\n", KN[a->body.kind], i.mode, legsWorking(*a), a->disabledParts, a->pos.x, a->pos.z, r.w.actorSim(id)->intent.move.x, r.w.actorSim(id)->intent.move.y, a->status, st.actor(i.target) ? length(st.actor(i.target)->pos - a->pos) : -1.f);
            stuckMax = std::max(stuckMax, s.second);
            for (uint16_t o : en) if (o < id) { Actor* b = st.actor(o); if (up(st, o) && !(b->status & ST_KNOCKED) && length(a->pos - b->pos) < .5f) crowd++; }
        }
        for (auto& [t, c] : on) maxAttack = std::max(maxAttack, c);
        int left = 0; for (uint16_t id : pl) left += up(st, id) && !(st.actor(id)->status & ST_DOWN);
        if (!alive || !left) break;
    }
    int pa = 0, ea = 0; for (auto i : pl) pa += up(r.w.st, i); for (auto i : en) ea += up(r.w.st, i);
    int ph = 0, eh = 0; for (auto i : pl) ph += r.hits[i]; for (auto i : en) eh += r.hits[i];
    printf("  %dp vs %zu: players left %d, enemies left %d, %.1fs | hits %d/%d | first strike %.1fs, max attackers %d, crowd %.2f, stuck %.1fs | ai %.3f ms bot %.3f ms/tick\n", players, en.size(), pa, ea, ticks / 120.f,
        ph, eh, first, maxAttack, crowd / (float)std::max(1, ticks), stuckMax, r.aiMs / r.ticks, botMs / r.ticks);
    CHECK(outside == 0, "enemy left the arena");
    CHECK(maxAttack <= 3, "too many attackers at once: %d", maxAttack);
    CHECK((first >= 0 && first < 9) || ticks < 9 * 120, "nobody attacks");
    CHECK(stuckMax < 4, "someone is stuck for %.1f s", stuckMax);
    CHECK(r.aiMs / r.ticks < 1.0, "AI too slow");    // loose: the build machines are shared
}

// An archer against a target that strafes and never fights back.
static void archery() {
    printf("== archery\n");
    uint16_t bow = firstOf(WC_BOW), xbow = firstOf(WC_CROSSBOW);
    if (!bow) { printf("  no bow in the tables, skipped\n"); return; }
    for (uint16_t def : {bow, xbow}) {
        Rig r(5); r.bowShim = true;
        uint16_t a = r.spawn(AK_ARCHER, TEAM_ENEMIES, {0, .05f, -5}, 0, def), b = r.spawn(AK_PLAYER, TEAM_PLAYERS, {0, .05f, 5}, PI, 0);
        r.w.st.actor(b)->player = 0;
        int shots = 0; std::map<uint32_t, float> best;
        for (int t = 0; t < 120 * 25; t++) {
            Intent in; in.yaw = PI; in.move.x = sinf(t / 120.f * 1.1f) > 0 ? .8f : -.8f; r.w.setIntent(b, in);
            r.step();
            for (auto& p : r.w.st.projectiles) if (p.owner == a) {
                float& d = best.try_emplace(p.id, 9.f).first->second;
                d = std::min(d, p.stuckPiece ? 0.f : length(p.x.pos - partPos(r.w.st, *r.w.st.actor(b), P_CHEST)));
            }
            if (!up(r.w.st, b)) break;
        }
        int near = 0; for (auto& [id, d] : best) { shots++; near += d < .45f; }
        printf("  %-12s shots %d, on the body %d, target %s\n", weaponDef(def).name, shots, near, up(r.w.st, b) ? "alive" : "dead");
        CHECK(shots >= 2 && near >= 1, "archer cannot hit a strafing target");
    }
}

// Somebody helpless on the floor who is not out of the fight (a broken spine, a faint) must not stall it.
static void lying() {
    printf("== lying target\n");
    for (const char* name : {"Langsverd", "Kortsverd", "Stridsklubbe", "Slakterkniv", "neve"}) {
        int wi = strcmp(name, "neve") ? -1 : 0; for (auto& d : weaponDefs()) if (d.id && !strcmp(d.name, name)) wi = d.id;
        if (wi < 0) continue;
        int landed = 0;   // the bout is chaotic, so the outcome of one seed differs between compilers
        for (uint32_t seed : {21u, 22u, 23u, 24u}) {
        Rig r(seed);
        uint16_t a = r.spawn(AK_RAIDER, TEAM_ENEMIES, {0, .05f, -3}, 0, wi), b = r.spawn(AK_PLAYER, TEAM_PLAYERS, {0, .05f, 1}, PI, 0);
        r.w.st.actor(b)->player = 0;
        float first = -1; int t = 0;
        for (; t < 120 * 14 && up(r.w.st, b); t++) {
            r.w.actorSim(b)->knock = .5f; r.w.setIntent(b, {}); r.step();
            if (first < 0 && r.hits[a]) first = t / 120.f;
        }
        AiInfo i{}; aiInfo(*r.ai, a, i);
        printf("  %-12s first hit %.1f s, %d hits in %d strikes, %s after %.1f s\n", name, first, r.hits[a], i.strikes, up(r.w.st, b) ? "alive" : "dead", t / 120.f);
        landed += first >= 0 && first < 9;
        }
        CHECK(landed >= 3, "%s hit a man on the floor in only %d of 4 bouts", name, landed);
    }
}

// Loses an arm, a weapon, a leg: must still do something sensible.
static void injuries() {
    printf("== injuries\n");
    for (int test = 0; test < 4; test++) {
        Rig r(11 + test);
        uint16_t a = r.spawn(test == 3 ? AK_FANATIC : AK_RAIDER, TEAM_ENEMIES, {0, .05f, -3}, 0, 2), b = r.spawn(AK_PLAYER, TEAM_PLAYERS, {0, .05f, 3}, PI, 0);
        r.w.st.actor(b)->player = 0;
        for (int t = 0; t < 60; t++) r.step();
        Actor* A = r.w.st.actor(a);
        const char* what[] = {"right arm gone", "disarmed", "leg gone", "both arms gone"};
        if (test == 0 || test == 3) r.w.splitPiece(A->piece[P_UARM_R], {0, 1, 0}, 0);
        if (test == 3) r.w.splitPiece(r.w.st.actor(a)->piece[P_UARM_L], {0, 1, 0}, 0);
        if (test == 1) r.w.drop(a, 0);
        if (test == 2) r.w.splitPiece(A->piece[P_THIGH_L], {0, 1, 0}, 0);
        std::map<std::string, float> modes; bool rearmed = false, kicked = false; int strikes = 0; float moved = 0; Vector3 from = r.w.st.actor(a)->pos;
        for (int t = 0; t < 120 * 9; t++) {
            r.w.setIntent(b, {});
            r.w.actorSim(a)->bleedMul = 0;
            r.step();
            Actor* q = r.w.st.actor(a); if (!up(r.w.st, a)) break;
            AiInfo i; if (aiInfo(*r.ai, a, i)) modes[i.mode] += SIM_DT, strikes = i.strikes;
            rearmed |= q->weapon[0] || q->weapon[1]; kicked |= (r.w.actorSim(a)->intent.buttons & B_KICK) != 0;
            moved = std::max(moved, length(q->pos - from));
        }
        printf("  %-15s alive %d rearmed %d kicked %d strikes %d moved %.1f |", what[test], up(r.w.st, a), rearmed, kicked, strikes, moved);
        for (auto& [m, t] : modes) printf(" %s %.1f", m.c_str(), t);
        printf("\n");
        if (test < 2) CHECK(rearmed, "never picked a weapon up again");
        if (test == 3) CHECK(kicked, "armless fanatic should kick");
        CHECK(moved > .5f, "gave up moving");
    }
}

// Walks people across an arena full of traps: nobody may enter a hazard or get stuck behind a column.
static void hazards() {
    printf("== hazards\n");
    Rig r(21); GameState& st = r.w.st; st.props.clear();
    auto prop = [&](PropType t, float x, float z) { Prop p; p.id = 9000 + (uint32_t)st.props.size(); p.type = t; p.x = p.prevX = {{x, .4f, z}, {0, 0, 0, 1}}; st.props.push_back(p); };
    for (float x : {-3.f, 0.f, 3.f}) prop(PROP_SPIKES, x, 0);
    prop(PROP_SAW, 1.5f, 3); prop(PROP_COLUMN, -1.5f, 3);
    uint16_t b = r.spawn(AK_PLAYER, TEAM_PLAYERS, {0, .05f, -5}, 0, 0); st.actor(b)->player = 0;
    std::vector<uint16_t> en; for (float x : {-3.f, -1.f, 1.f, 3.f}) en.push_back(r.spawn(AK_RAIDER, TEAM_ENEMIES, {x, .05f, 8}, PI, 2));
    float worst = 9; int arrived = 0;
    for (int t = 0; t < 120 * 8; t++) {
        r.w.setIntent(b, {}); r.w.actorSim(b)->bleedMul = 0; r.step();
        if (!up(st, b)) break;
        for (uint16_t e : en) for (auto& p : st.props) if (p.type == PROP_SPIKES || p.type == PROP_SAW) worst = std::min(worst, length(Vector3{st.actor(e)->pos.x - p.x.pos.x, 0, st.actor(e)->pos.z - p.x.pos.z}));
    }
    for (uint16_t e : en) arrived += length(st.actor(e)->pos - st.actor(b)->pos) < 5.5f;
    if (argc_v) for (uint16_t e : en) { AiInfo i{}; aiInfo(*r.ai, e, i); printf("   %.1f %.1f %s\n", st.actor(e)->pos.x, st.actor(e)->pos.z, i.mode); }
    printf("  closest to a trap %.2f m, %d of 4 got across\n", worst, arrived);
    CHECK(worst > .85f, "walked into a trap");
    CHECK(arrived >= 3, "traps stop them completely");
}

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    argc_v = argc > 1 ? argc - 1 : 0;
    bool longRun = argc > 1 && !strcmp(argv[1], "long");
    if (argc == 4) { ActorKind a = (ActorKind)atoi(argv[2]), b = (ActorKind)atoi(argv[3]); duel(a, b, 1); duel(a, b, 1, 25, 7); return 0; }
    accuracy();
    archery();
    lying(); injuries();
    hazards();
    printf("== packs\n");
    using L = std::initializer_list<ActorKind>;
    const L early{AK_PEASANT, AK_PEASANT, AK_PEASANT}, mixed{AK_RAIDER, AK_PEASANT, AK_SWORDSMAN, AK_ARCHER, AK_SHIELDBEARER, AK_PEASANT, AK_FANATIC},
        big{AK_RAIDER, AK_RAIDER, AK_KNIGHT, AK_ARCHER, AK_ARCHER, AK_SHIELDBEARER, AK_SHIELDBEARER, AK_BRUTE, AK_FANATIC, AK_FANATIC, AK_PEASANT, AK_SWORDSMAN};
    for (int s = 1; s <= (longRun ? 5 : 1); s++) { pack(1, early, s, 40); pack(2, mixed, s, 30); pack(4, big, s, longRun ? 30.f : 8.f); }
    printf("== duels\n");
    int n = longRun ? 10 : 3;
    auto r1 = duel(AK_SWORDSMAN, AK_PEASANT, n);
    CHECK(r1.a >= r1.b && r1.hitsA > 0 && r1.firstStrike < 8, "a swordsman should beat a peasant");
    auto r2 = duel(AK_KNIGHT, AK_RAIDER, n);
    CHECK(r2.hitsA && r2.hitsB, "no contact in the duel");
    if (longRun) {
        duel(AK_FANATIC, AK_SWORDSMAN, n); duel(AK_BRUTE, AK_SWORDSMAN, n); duel(AK_KNIGHT, AK_PEASANT, n); duel(AK_ARCHER, AK_PEASANT, n); duel(AK_SHIELDBEARER, AK_RAIDER, n);
        duel(AK_BOSS_BUTCHER, AK_KNIGHT, n); duel(AK_BOSS_TWINBLADE, AK_KNIGHT, n); duel(AK_BOSS_KING, AK_KNIGHT, n);
    }
    if (failures) printf("%d FAILED\n", failures);
    return failures != 0;
}
