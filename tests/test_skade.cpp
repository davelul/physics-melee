// Headless checks of the damage model: a scripted free-flying weapon against a standing body.
// Prints a table of outcomes by weapon, speed and body part.
#include <chrono>
#include <cstdio>
#include <cstring>
#include "sim/damage.h"
#include "sim/world_impl.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL line %d: %s  ", __LINE__, #c); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static uint16_t weaponBy(WeaponClass cls, uint16_t prefer) {
    if (weaponDef(prefer).id == prefer && weaponDef(prefer).cls == cls) return prefer;
    for (auto& d : weaponDefs()) if (d.cls == cls) return d.id;
    WeaponDef d = weaponDef(1);      // content not merged yet: a stand-in
    d.id = (uint16_t)weaponDefs().size(); d.cls = cls; d.onHit = 0;
    if (cls == WC_MACE1H) d.mass = 1.35f, d.length = .62f, d.com = .45f, d.twoHanded = false, d.zones = {{Z_BLUNT, {0, .5f, 0}, {0, .62f, 0}, {}, .055f, 0}};
    if (cls == WC_BOW) d.projSpeed = 56, d.projMass = .06f, d.zones.clear();
    const_cast<std::vector<WeaponDef>&>(weaponDefs()).push_back(d);
    return d.id;
}
static uint16_t armorBy(Mat m, PartId part) {
    for (auto& d : armorDefs()) if (d.mat == m && (d.parts & (1u << part))) return d.id;
    ArmorDef d{(uint16_t)armorDefs().size(), "test", 0xFFFF, m, m == M_STEEL ? .0025f : .01f, m == M_STEEL ? 1.5f : .95f, 500, 2, 1, 1, 0};
    const_cast<std::vector<ArmorDef>&>(armorDefs()).push_back(d);
    return d.id;
}

struct Rig {
    SimWorld w; uint16_t victim, attacker; uint32_t weapon;
    int ev[EV_COUNT]{}; std::vector<Event> log;
    explicit Rig(uint16_t def, float bulk = 1) {
        w.loadArena(0, 1);
        BodyDef b; b.kind = AK_SWORDSMAN; b.bulk = bulk;
        victim = w.spawnActor(b, TEAM_ENEMIES, {0, 0, 0}, 0, nullptr);
        attacker = w.spawnActor(b, TEAM_PLAYERS, {0, 0, 9}, 0, nullptr);
        weapon = w.spawnWeapon(def, {{0, 1, 9}, {0, 0, 0, 1}});
        w.equip(attacker, weapon, 0);
    }
    Actor& v() { return *w.st.actor(victim); }
    Piece* part(PartId p) { return w.st.piece(v().piece[p]); }
    CombatState& cs() { return *w.im->combat; }
    void collect() { for (auto& e : w.st.events) ev[e.type]++, log.push_back(e); w.st.events.clear(); }
    // Weapon moves by its own momentum only; `contact` = point along the blade that meets `target`.
    void fly(Vector3 target, Vector3 dir, Vector3 blade, float along, float speed, bool edgeOn = true, float seconds = .12f) {
        WeaponEntity& e = *w.st.weapon(weapon);
        dir = normalize(dir); blade = normalize(blade);
        const float dt = SIM_DT;
        Vector3 side = edgeOn ? dir : cross(dir, blade);
        e.x.rot = quatFromUpSide(blade, side);
        e.x.pos = target - e.x.dir({0, along, 0}) - dir * .45f; e.prevX = e.x; e.vel = dir * speed; e.angVel = {};
        float gone = 0;
        for (int k = 0; k < (int)(seconds / dt) || (gone < .9f && k < 40); k++) {
            WeaponEntity& x = *w.st.weapon(weapon);
            x.prevX = x.x; x.x.pos += x.vel * dt; gone += length(x.vel) * dt;
            combatStep(cs(), w, dt); collect();
            for (auto& p : w.st.pieces) p.prevX = p.x;
        }
    }
    void live(float seconds, float* deathAt = nullptr) {
        for (int k = 0; k < (int)(seconds / SIM_DT) && v().alive; k++) { w.step(); collect(); if (deathAt && !v().alive) *deathAt = k * SIM_DT; }
    }
};
static uint32_t partSplit(Rig& r, PartId p) {
    for (auto& e : r.log) if (e.type == EV_SPLIT) if (auto* q = r.w.st.piece(e.b)) if (q->part == p) return e.b;
    return 0;
}
static void plate(Rig& r, PartId part, uint16_t def) {
    r.w.setArmor(r.victim, part, def);
    Piece* p = r.part(part);
    if (p->armorMesh) return;
    auto m = std::make_shared<CpuMesh>(*p->flesh);     // anatomy not merged yet: a slightly larger shell
    for (auto& x : m->v) x.p = x.p * 1.08f, x.surf = SURF_METAL;
    p->armor = def; p->armorHp = 1; p->armorMesh = m;
}

static void outcomes() {
    struct W { WeaponClass c; uint16_t id; float along; };
    const W ws[] = {{WC_DAGGER, 4, .3f}, {WC_SWORD1H, 7, .6f}, {WC_SWORD2H, 1, .75f}, {WC_SWORD2H, 13, 1.f}, {WC_AXE1H, 18, .56f}, {WC_AXE2H, 20, 1.2f}, {WC_MACE1H, 23, .56f}, {WC_HAMMER2H, 27, .9f}};
    const PartId ps[] = {P_HAND_L, P_LARM_L, P_UARM_L, P_SHIN_L, P_THIGH_L, P_HEAD, P_BELLY, P_CHEST};
    printf("%-22s %4s", "X = av, tall = cm dypt", "m/s");
    for (auto p : ps) printf(" %-10.10s", partInfo(p).name + (strstr(partInfo(p).name, "venstre") ? 8 : 0));
    printf("\n");
    for (auto& x : ws) {
        if (weaponDef(x.id).id != x.id || weaponDef(x.id).cls != x.c) continue;
        for (float sp : {5.f, 9.f, 14.f, 20.f}) {
            printf("%-22.22s %4.0f", weaponDef(x.id).name, sp);
            for (auto part : ps) {
                Rig r(x.id);
                Piece* p = r.part(part);
                Vector3 at = p->x.pos; if (part == P_HEAD) at.y -= .02f;
                Vector3 dir{-1, 0, 0}, blade{0, 0, 1};     // from the victim's left, blade level; the trunk from the front
                if (part <= P_CHEST) dir = {0, 0, -1}, blade = {-1, 0, 0};
                const float before = p->flesh->volume();
                r.fly(at, dir, blade, x.along, sp);
                p = r.part(part);
                float cm = 0; for (auto& wd : p ? p->wounds : std::vector<Wound>{}) cm = std::max(cm, wd.depth * 100);
                bool off = !p || p->flesh->volume() < before * .85f;
                char s[32]; snprintf(s, sizeof s, "%s%.1f%s%s", off ? "X " : "", cm, r.ev[EV_BONE_BREAK] ? "b" : "", !r.v().alive ? "!" : "");
                printf(" %-10s", s);
            }
            printf("\n");
        }
    }
}

int main(int argc, char** argv) {
    if (argc > 1) { outcomes(); return 0; }
    const Vector3 F{0, 0, 1}, INW{-1, 0, 0};
    // a clean fast swing takes the arm off exactly where the blade went
    for (float tilt : {0.f, .5f}) for (PartId part : {P_UARM_L, P_LARM_L}) {
        Rig r(1);
        Vector3 at = r.part(part)->x.pos, blade = normalize(Vector3{0, tilt, 1});
        r.fly(at, INW, blade, .75f, 15);
        uint32_t id = 0; const Event* sp = nullptr;
        for (auto& e : r.log) if (e.type == EV_SPLIT && r.w.st.piece(e.a)->part == part) { sp = &e; id = e.b; }
        CHECK(sp, "arm not severed (part %d)", part);
        if (!sp) continue;
        Vector3 n = normalize(cross(blade, INW));
        float ang = acosf(std::min(1.f, fabsf(dot(n, sp->n)))) * RAD2DEG;
        const Piece* q = r.w.st.piece(id);
        const CutPlane& c = q->cuts.back();
        float off = fabsf(dot(q->x.inv(at), c.n) - c.d);
        printf("arm %d tilt %.1f: plane %.1f deg, %.1f mm from the blade's path, dismember=%d\n", part, tilt, ang, off * 1000, r.ev[EV_DISMEMBER]);
        CHECK(ang < 10, "%.1f", ang); CHECK(off < .02f, "%.3f", off);
        CHECK(r.ev[EV_DISMEMBER] >= 1, "no dismember event");
        CHECK(r.ev[EV_CUT] >= 2, "cut events %d", r.ev[EV_CUT]);
        r.live(.1f);
        CHECK(r.v().partDisabled(P_HAND_L), "hand still works");
    }
    // straight through a joint, where two pieces overlap
    for (PartId part : {P_LARM_L, P_HAND_L, P_SHIN_L, P_FOOT_L, P_UARM_L}) for (float dy : {-.012f, .012f}) {
        Rig r(1); PartInfo pi = partInfo(part);
        Vector3 at = r.v().pos + pi.joint + Vector3{0, dy, 0};
        if (partSdf(r.v().body, part, at - pi.centre) > -.01f) continue;      // stand-in anatomy has gaps here
        r.fly(at, INW, F, .75f, 17);
        CHECK(r.ev[EV_DISMEMBER] > 0, "joint of part %d, %+.0f mm: splits %d", part, dy * 1000, r.ev[EV_SPLIT]);
    }
    {   // a slow touch leaves a gash whose tip lies where the edge stopped
        Rig r(1); Vector3 at = r.part(P_UARM_L)->x.pos;
        r.fly(at, INW, F, .75f, 4);
        CHECK(!r.ev[EV_SPLIT], "slow touch severed");
        Piece* p = r.part(P_UARM_L);
        CHECK(p->wounds.size() == 1 && p->wounds[0].kind == Wound::GASH, "wounds %d", (int)p->wounds.size());
        if (!p->wounds.empty()) {
            const Wound& g = p->wounds[0];
            printf("gash: depth %.1f cm, half length %.1f cm, tip y %.3f\n", g.depth * 100, g.halfLen * 100, g.tip.y);
            CHECK(g.depth > .004f && g.depth < .07f && fabsf(g.tip.y) < .01f, "%.3f", g.depth);
            CHECK(fabsf(dot(g.dir, INW)) > .98f && fabsf(dot(g.dir, g.edge)) < .02f, "gash axes");
        }
        // the same cut again and again finishes the job
        int n = 1; for (; n < 12 && !r.ev[EV_SPLIT]; n++) r.fly(at, INW, F, .75f, 5);
        printf("severed after %d weak cuts in the same place\n", n);
        CHECK(r.ev[EV_SPLIT], "never came off");
    }
    {   // plate stops a longsword and is dented
        Rig r(1); plate(r, P_CHEST, armorBy(M_STEEL, P_CHEST));
        r.fly(r.part(P_CHEST)->x.pos, F, INW, .75f, 14);
        CHECK(!r.ev[EV_SPLIT] && r.ev[EV_ARMOR_HIT] && r.ev[EV_ARMOR_DENT], "split %d hit %d dent %d", r.ev[EV_SPLIT], r.ev[EV_ARMOR_HIT], r.ev[EV_ARMOR_DENT]);
        for (auto& g : r.part(P_CHEST)->wounds) CHECK(g.kind != Wound::GASH, "cut through plate");
        CHECK(r.part(P_CHEST)->armorHp < 1, "no wear");
    }
    {   // mace: bones break, nothing is cut, and plate deforms much more than under a sword
        uint16_t mace = weaponBy(WC_MACE1H, 23);
        Rig r(mace); r.fly(r.part(P_LARM_L)->x.pos, INW, F, .56f, 13);
        CHECK(r.ev[EV_BONE_BREAK] && !r.ev[EV_SPLIT] && !r.ev[EV_CUT] && r.ev[EV_CRUSH], "break %d", r.ev[EV_BONE_BREAK]);
        r.live(.1f); CHECK(r.v().partDisabled(P_HAND_L), "broken arm still works");
        Rig q(mace); plate(q, P_CHEST, armorBy(M_STEEL, P_CHEST));
        int blows = 0; float deepest = 0;
        for (; blows < 40 && q.part(P_CHEST)->armor; blows++) { if (argc > 1) printf("hp %.2f\n", q.part(P_CHEST)->armorHp); q.fly(q.part(P_CHEST)->x.pos, F, INW, .56f, 13); for (auto& d : q.part(P_CHEST)->dents) deepest = std::max(deepest, d.depth); }
        printf("plate gave way after %d mace blows, deepest dent %.1f cm\n", blows, deepest * 100);
        CHECK(blows > 1 && blows < 30 && q.ev[EV_ARMOR_BREAK] && deepest > .008f, "blows %d", blows);
    }
    {   // arrow through the heart
        Rig r(1); uint16_t bow = weaponBy(WC_BOW, 42);
        const Piece* ch = r.part(P_CHEST);
        Vector3 heart{}; int n = 0;
        for (float x = -.16f; x < .16f; x += .01f) for (float y = -.16f; y < .16f; y += .01f) for (float z = -.12f; z < .12f; z += .01f)
            if (tissueAt(r.v().body, P_CHEST, {x, y, z}) == M_HEART) heart += Vector3{x, y, z}, n++;
        if (!n) printf("SKIP: this anatomy has no heart\n");
        else {
            heart = ch->x.apply(heart * (1.f / n));
            r.w.spawnProjectile(bow, r.attacker, heart + Vector3{0, .003f, 2}, {0, 0, -56});
            for (int k = 0; k < 12; k++) { combatStep(r.cs(), r.w, SIM_DT); r.collect(); }
            CHECK(r.ev[EV_ARROW_HIT] == 1 && r.w.st.projectiles.size() == 1, "hit %d", r.ev[EV_ARROW_HIT]);
            float t = -1; r.live(8, &t);
            int cause = -1; for (auto& e : r.log) if (e.type == EV_DEATH) { cause = e.i; CHECK(e.b == r.attacker, "no credit"); }
            printf("arrow in the heart: dead after %.1f s, cause %d\n", t, cause);
            CHECK(t >= 0 && cause == DC_HEART, "alive");
        }
        Rig s(1); s.w.spawnProjectile(bow, s.attacker, s.part(P_THIGH_R)->x.pos + Vector3{0, 0, 2}, {0, 0, -30});
        for (int k = 0; k < 20; k++) { combatStep(s.cs(), s.w, SIM_DT); s.collect(); }
        const Projectile& a = s.w.st.projectiles[0];
        CHECK(a.stuckPiece == s.v().piece[P_THIGH_R] && partSdf(s.v().body, P_THIGH_R, s.part(P_THIGH_R)->x.inv(a.x.pos)) < .0f, "arrow not in the thigh");
        s.live(1); CHECK(s.v().alive, "one arrow in the thigh killed");
    }
    {   // a severed leg bleeds out
        Rig r(1); Piece* p = r.part(P_THIGH_L);
        r.w.splitPiece(p->id, {0, 1, 0}, .02f); r.collect();
        r.cs().inj[r.v().piece[P_THIGH_L]].artery = 1;
        float t = -1; r.live(60, &t);
        int cause = -1; for (auto& e : r.log) if (e.type == EV_DEATH) cause = e.i;
        printf("severed leg: dead after %.1f s, cause %d\n", t, cause);
        CHECK(t > 6 && t < 35 && cause == DC_BLOOD, "%.1f", t);
    }
    {   // thrusts: through the belly, stuck in it or stopped by plate
        for (int k = 0; k < 3; k++) {
            Rig r(1); if (k == 2) plate(r, P_CHEST, armorBy(M_STEEL, P_CHEST));
            Piece* p = r.part(k == 2 ? P_CHEST : P_BELLY);
            float speed = k == 0 ? 3.f : 7.f, len = weaponDef(1).length;
            r.fly(p->x.pos + Vector3{.03f, 0, 0}, F * -1.f, F * -1.f, len - .2f, speed, false, .25f);
            p = r.part(k == 2 ? P_CHEST : P_BELLY);
            float d = 0; for (auto& x : p->wounds) if (x.kind == Wound::STAB) d = std::max(d, x.depth);
            printf("thrust %d at %.0f m/s: %.1f cm deep, stabs %d dents %d\n", k, speed, d * 100, r.ev[EV_STAB], r.ev[EV_ARMOR_DENT]);
            if (k == 2) CHECK(d == 0 && r.ev[EV_ARMOR_HIT], "through plate"); else CHECK(d > (k ? .12f : .02f) && !r.ev[EV_SPLIT], "%.3f", d);
        }
    }
    {   // spine
        Rig r(1); r.cs().inj[r.v().piece[P_BELLY]].spine = 1;
        r.live(.5f);
        CHECK(r.v().partDisabled(P_THIGH_L) && r.v().partDisabled(P_FOOT_R) && !r.v().partDisabled(P_HAND_R) && r.v().alive, "%x", r.v().disabledParts);
        CHECK(r.v().status & ST_KNOCKED, "still standing");
    }
    {   // beheading
        Rig r(1); r.w.st.actor(r.attacker)->player = 0;
        Vector3 neck = r.v().pos + Vector3{0, partInfo(P_HEAD).joint.y + .015f, 0};
        r.fly(neck, {1, 0, 0}, {0, 0, 1}, .75f, 15);
        r.live(4);
        int cause = -1; for (auto& e : r.log) if (e.type == EV_DEATH) cause = e.i;
        printf("neck at 15 m/s: splits %d cause %d\n", r.ev[EV_SPLIT], cause);
        CHECK(cause == DC_DECAP, "cause %d", cause);
        CHECK(r.w.st.timeScale == 1, "slow motion never ended");
    }
    {   // a saw blade creeping through a leg: one growing gash, then off
        Rig r(1); int n = 0; size_t most = 0;
        Vector3 at = r.part(P_SHIN_L)->x.pos + Vector3{.2f, 0, 0};
        for (; n < 200 && !r.ev[EV_SPLIT]; n++) {
            Vector3 s = at - Vector3{n * .004f, 0, 0}, h{0, 0, .2f}, m{.004f, 0, 0};
            hurtSlice(r.w, r.v().piece[P_SHIN_L], s - h, s + h, s - m - h, s - m + h, 20, 0); r.collect();
            if (Piece* p = r.part(P_SHIN_L)) most = std::max(most, p->wounds.size());
        }
        CHECK(r.ev[EV_SPLIT] == 1 && most == 1, "saw: %d ticks, %d wounds", n, (int)most);
    }
    {   // a blast tears limbs off nearby and only shoves far away
        Rig r(1); hurtExplosion(r.w, r.v().pos + Vector3{.3f, .3f, .3f}, 4, 900, r.attacker); r.live(.5f);
        printf("explosion: %d splits, alive %d\n", r.ev[EV_SPLIT], r.v().alive);
        CHECK(r.ev[EV_SPLIT] >= 1 && r.ev[EV_CRUSH] > 3, "blast");
    }
    {   // healing
        Rig r(1); r.fly(r.part(P_UARM_L)->x.pos, INW, F, .75f, 6); r.live(2);
        healActor(r.w, r.victim, 1); r.live(.1f);
        CHECK(r.part(P_UARM_L) && r.part(P_UARM_L)->wounds.empty() && r.v().blood > .99f && r.v().hp > .97f, "hp %.2f", r.v().hp);
    }
    {   // players do not cut each other
        Rig r(1); r.w.st.actor(r.attacker)->player = 0; r.v().player = 1; r.v().team = TEAM_PLAYERS;
        r.fly(r.part(P_UARM_L)->x.pos, INW, F, .75f, 18);
        CHECK(!r.ev[EV_CUT] && !r.ev[EV_SPLIT] && r.part(P_UARM_L)->wounds.empty(), "friendly fire");
    }
    {   // a maul to the skull
        uint16_t maul = weaponBy(WC_HAMMER2H, 27);
        if (weaponDef(maul).zones[0].type == Z_BLUNT) {
            Rig r(maul); r.fly(r.part(P_HEAD)->x.pos, F * -1.f, {-1, 0, 0}, .9f, 14); r.live(1);
            printf("maul to the head: splits %d, brain spills %d, alive %d\n", r.ev[EV_SPLIT], r.ev[EV_ORGAN_SPILL], r.v().alive);
            CHECK(!r.v().alive && r.ev[EV_SPLIT] >= 2 && r.ev[EV_ORGAN_SPILL] >= 1, "tough skull");
        }
    }
    {   // frozen flesh shatters
        Rig r(1); applyStatus(r.w, r.victim, ST_FROZEN);
        r.fly(r.part(P_UARM_L)->x.pos, INW, F, .75f, 10);
        CHECK(r.ev[EV_SPLIT] >= 2, "splits %d", r.ev[EV_SPLIT]);
    }
    {   // cost with twelve fighters in a heap, blades swinging
        SimWorld w; w.loadArena(0, 1);
        std::vector<uint16_t> ids;
        for (int k = 0; k < 12; k++) {
            BodyDef b; b.kind = AK_SWORDSMAN; b.seed = k + 1;
            uint16_t id = w.spawnActor(b, k & 1 ? TEAM_ENEMIES : TEAM_PLAYERS, {(k % 4) * .8f, 0, (k / 4) * .8f}, k * .5f, nullptr);
            w.equip(id, w.spawnWeapon(1, {}), 0); ids.push_back(id);
        }
        double sum = 0, worst = 0; int n = 0;
        for (int k = 0; k < 480; k++) {
            for (size_t j = 0; j < ids.size(); j++) if (w.actorSim(ids[j])) { Intent in; in.yaw = j * .5f; in.blade = {sinf(k * .06f + j), .3f}; w.setIntent(ids[j], in); }
            for (auto& a : w.st.actors) a.blood = 1;
            w.step(); w.st.events.clear();
            // the same work once more, on its own, to time it
            auto t0 = std::chrono::steady_clock::now();
            combatStep(*w.im->combat, w, SIM_DT); vitalsStep(w, SIM_DT);
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            w.st.events.clear(); sum += ms; worst = std::max(worst, ms); n++;
        }
        printf("12 fighters, %d pieces: %.3f ms/tick, worst %.2f ms\n", (int)w.st.pieces.size(), sum / n, worst);
        CHECK(sum / n < 1.5, "too slow");
    }
    printf(fails ? "%d failures\n" : "ok\n", fails);
    return fails != 0;
}
