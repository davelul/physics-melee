#include "world/hazards.h"
#include <algorithm>
#include <map>
#include <mutex>
#include "sim/combat.h"

namespace {
const Vector3 UP{0, 1, 0};
struct Fuse { float t; uint16_t by; };
struct Embers { Vector3 pos; float t; };
struct Memory {                                 // what GameState does not carry, one per simulation
    const ArenaDef* arena = nullptr;
    uint32_t tick = 0;
    std::map<uint32_t, Fuse> fuse;              // prop id
    std::map<uint64_t, uint32_t> next;          // (kind, thing, victim) -> first tick it may happen again
    std::map<uint32_t, bool> spilled;
    std::vector<Embers> embers;
    static uint64_t key(int kind, uint32_t a, uint32_t b) { return (uint64_t)kind << 56 | (uint64_t)(a & 0xffffff) << 32 | b; }
    bool ready(int kind, uint32_t a, uint32_t b, uint32_t now, uint32_t ticks) {
        uint32_t& n = next[key(kind, a, b)];
        if (now < n) return false;
        n = now + ticks; return true;
    }
};
Memory& memoryOf(const SimWorld& w) {
    static std::mutex mx; static std::map<const SimWorld*, Memory> all;
    std::scoped_lock l(mx);
    return all[&w];
}
enum { K_SPIKE, K_FIRE, K_LAVA, K_SPARK, K_SHOVE, K_SIZZLE };

bool cuttable(const Piece& p) { return p.flesh && (p.attached || p.age < 8); }
void burn(SimWorld& w, Memory& m, uint32_t thing, uint16_t actor, Vector3 at, float seconds) {
    if (!m.ready(K_FIRE, thing, actor, w.st.tick, 60)) return;
    applyStatus(w, actor, ST_BURN, seconds);
    w.emit({EV_FIRE, M_NONE, 1, actor, thing, at, UP, {}, .6f});
}

// A crescent on a long rod: only the half that leads cuts, along the plane of the swing.
void pendulum(SimWorld& w, Memory& m, const Prop& p) {
    const float L = PENDULUM_LEN * p.scale, R = PENDULUM_BLADE * p.scale;
    const Vector3 low{0, -L, 0}, travel = p.x.invDir(p.x.apply(low) - p.prevX.apply(low));
    if (fabsf(travel.x) < .015f) return;        // turning: it hangs almost still
    const float s = travel.x > 0 ? 1.f : -1.f, k = fabsf(travel.x) / .09f;
    auto rim = [&](float u) { return Vector3{sinf(u) * R * s, R - L - cosf(u) * R, 0}; };
    std::vector<uint32_t> ids;
    for (auto& q : w.st.pieces) if (cuttable(q)) {
        Vector3 l = p.x.inv(q.x.pos), c = l - Vector3{0, R - L, 0};
        if (fabsf(l.z) < .42f && fabsf(c.x) < R + .45f && c.y < .75f && c.y > -R - .45f) ids.push_back(q.id);
    }
    int n = 0;
    for (uint32_t id : ids) for (int part = 0; part < 2 && n < 10; part++) {
        Vector3 a = rim(part ? .5f : -.12f), b = rim(part ? 1.12f : .55f);
        const Piece* q = w.st.piece(id);
        if (!q) break;
        uint16_t who = q->actor; bool on = q->attached;
        if (hurtSlice(w, id, p.prevX.apply(a), p.prevX.apply(b), p.x.apply(a), p.x.apply(b), 320 * k * k, 0) <= 0) continue;
        n++;
        if (on && m.ready(K_SHOVE, p.id, who, w.st.tick, 90)) { w.shove(who, p.x.dir({s, 0, 0}) * (2.6f * k)); w.knockdown(who, .9f); }
    }
}

// The disc is a cutting plane; teeth pass so often that each tick sweeps the sector that faces the piece.
void saw(SimWorld& w, Memory& m, const Prop& p) {
    const float R = .78f * p.scale;
    const Vector3 c = p.x.pos, n = p.x.dir({0, 0, 1}), side = normalize(cross(UP, n));
    std::vector<uint32_t> ids;
    std::map<uint16_t, int> bits;               // it cuts meat, it does not make mince
    for (auto& q : w.st.pieces) if (!q.attached) bits[q.actor]++;
    for (auto& q : w.st.pieces) if (q.flesh && bits[q.actor] < (q.attached ? 16 : 10) && (q.attached || (q.age > .7f && q.age < 12))) {
        Vector3 d = q.x.pos - c;
        if (fabsf(dot(d, n)) < .32f && length(d) < R + .35f) ids.push_back(q.id);
    }
    int done = 0;
    for (uint32_t id : ids) {
        const Piece* q = w.st.piece(id);
        if (!q || done >= 4) continue;
        Vector3 d = q->x.pos - c; uint16_t who = q->actor; bool on = q->attached;
        float f = std::clamp(atan2f(dot(d, UP), dot(d, side)), .1f, PI - .1f);
        float e = 0;
        for (int k = 0; k < 4; k++) {           // counter-clockwise about n, like the blade
            float u0 = f + (k - 2) * .3f, u1 = u0 + .32f;
            Vector3 r0 = side * cosf(u0) + UP * sinf(u0), r1 = side * cosf(u1) + UP * sinf(u1);
            e += hurtSlice(w, id, c + r0 * (R * .08f), c + r0 * R, c + r1 * (R * .08f), c + r1 * R, 16, 0);
        }
        if (e <= 0) continue;
        done++;
        Vector3 fling = UP * cosf(f) - side * sinf(f);
        if (const Piece* q2 = w.st.piece(id); q2 && !q2->attached) w.impulse(id, q2->x.pos, (fling + UP * .4f) * .8f);
        if (on && m.ready(K_SHOVE, p.id, who, w.st.tick, 100)) { w.shove(who, fling * 1.5f); w.knockdown(who, 1.1f); }
    }
}

void spikes(SimWorld& w, Memory& m, const Prop& p) {
    float floorY = 0, high = -1;                // the floor is the prop's resting height; tips stand `high` above it
    for (auto& h : w.arena()->props) if (h.type == PROP_SPIKES && hypotf(h.x.pos.x - p.x.pos.x, h.x.pos.z - p.x.pos.z) < .05f) floorY = h.x.pos.y, high = p.x.pos.y - floorY + SPIKE_RISE * p.scale;
    if (high < .2f * p.scale) return;
    const bool shooting = p.x.pos.y - p.prevX.pos.y > .02f;
    struct Hit { uint32_t id; uint16_t actor; float y; Vector3 l; };
    std::vector<Hit> hits;
    for (auto& q : w.st.pieces) if (cuttable(q)) {
        Vector3 l = p.x.inv(q.x.pos) / p.scale;
        if (fabsf(l.x) < .74f && fabsf(l.z) < .74f && q.x.pos.y - floorY < 1.f && q.x.pos.y > floorY - .1f) hits.push_back({q.id, q.actor, q.x.pos.y, l});
    }
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.y != b.y ? a.y < b.y : a.id < b.id; });
    std::map<uint16_t, int> count;
    for (auto& h : hits) {
        if (count[h.actor] >= 4 || m.next[Memory::key(K_SPIKE, p.id, h.id)] > w.st.tick) continue;
        // the nearest spike under this part, then its neighbour
        for (int k = 0; k < 2; k++) {
            float gx = std::clamp(roundf(h.l.x / .36f + 1.5f), 0.f, 3.f), gz = std::clamp(roundf(h.l.z / .36f + 1.5f), 0.f, 3.f);
            if (k) gx = std::clamp(h.l.x / .36f + 1.5f > gx ? gx + 1 : gx - 1, 0.f, 3.f);
            Vector3 root = p.x.apply(Vector3{(gx - 1.5f) * .36f, 0, (gz - 1.5f) * .36f} * p.scale); root.y = floorY - .02f;
            if (h.y - root.y > high + .3f) break;
            if (hurtStab(w, h.id, root, UP, shooting ? 190.f : 70.f, .045f, 0) <= 0) continue;
            count[h.actor]++;
            m.next[Memory::key(K_SPIKE, p.id, h.id)] = w.st.tick + 170;   // once per eruption
            if (shooting) w.impulse(h.id, root, UP * 14);
            break;
        }
    }
    for (auto& [who, n] : count) if (shooting && n) w.weaken(who, P_CHEST, .5f);
}

void spillLoot(SimWorld& w, const Prop& p) {
    Rng r(p.id * 7919u + w.st.run.seed);
    if (w.st.pickups.size() >= 40 || !r.chance(.6f)) return;
    Pickup k; k.id = 0x50000000u | p.id; k.pos = p.x.pos; k.pos.y = w.arena() ? arenaFloorHeight(*w.arena(), k.pos.x, k.pos.z) : 0;
    bool food = r.chance(.35f); k.kind = food ? IK_HEAL : IK_GOLD; k.amount = food ? 12 : 3 + r.i(5);
    w.st.pickups.push_back(k);
}
void breakBarrel(SimWorld& w, Prop& p, Vector3 dir) {
    p.broken = true;
    w.emit({EV_CLASH, M_WOOD, 2, 0, p.id, p.x.pos, dir, UP, 160});
    spillLoot(w, p);
}
void explode(SimWorld& w, Memory& m, uint32_t id, uint16_t by) {
    Prop* p = GameState::findIn(w.st.props, id);
    if (!p || p->broken) return;
    p->broken = true;
    const Vector3 at = p->x.pos + Vector3{0, .1f, 0};
    w.emit({EV_EXPLOSION, M_WOOD, 0, by, id, at, UP, {}, BLAST_RADIUS});
    for (auto& a : w.st.actors) if (a.id != by && a.player < 0 && length(a.pos - at) < BLAST_RADIUS + 1) if (auto* s = w.actorSim(a.id)) if (by) s->lastHitBy = by;
    hurtExplosion(w, at, BLAST_RADIUS, 900, 0, 0);   // powder has no friends
    for (auto& a : w.st.actors) if (a.alive && length(a.pos + UP - at) < BLAST_RADIUS * .45f) applyStatus(w, a.id, ST_BURN, 2.5f);
    for (auto& q : w.st.props) if (!q.broken) {
        float d = length(q.x.pos - at);
        if (q.type == PROP_EXPLOSIVE && d < BLAST_RADIUS) lightFuse(w, q.id, .08f + .06f * d, by);
        if (q.type == PROP_BARREL && d < BLAST_RADIUS * .6f) breakBarrel(w, q, normalize(q.x.pos - at));
    }
    m.embers.push_back({{at.x, w.arena() ? arenaFloorHeight(*w.arena(), at.x, at.z) : 0, at.z}, 2.5f});
}

void barrels(SimWorld& w, Memory& m, float dt) {
    std::vector<Prop*> live;
    for (auto& p : w.st.props) if (!p.broken && (p.type == PROP_EXPLOSIVE || p.type == PROP_BARREL)) live.push_back(&p);
    if (live.empty()) return;
    // The app clears events per frame, not per tick, so some are seen twice; every reaction below is harmless to repeat.
    auto& ev = w.st.events; const size_t end = ev.size();
    for (size_t k = end > 300 ? end - 300 : 0; k < end; k++) {
        const Event e = ev[k];
        if (e.type != EV_CLASH && e.type != EV_KICK && e.type != EV_FIRE && e.type != EV_EXPLOSION) continue;
        for (Prop* p : live) {
            if (p->broken) continue;
            const bool boom = p->type == PROP_EXPLOSIVE; const float d = length(p->x.pos - e.pos);
            if (e.type == EV_CLASH && e.b == p->id && e.i != 2) {
                const WeaponEntity* by = w.st.weapon(e.a); uint16_t who = by ? by->holder : 0;
                if (!e.a) { if (boom && e.mag > 45) lightFuse(w, p->id, .4f, 0); else if (!boom && e.mag > 55) breakBarrel(w, *p, e.dir); }
                else if (boom) { if (e.mag > 12) lightFuse(w, p->id, e.mag > 160 ? .02f : FUSE_TIME, who); }
                else if (e.mag > 45) breakBarrel(w, *p, normalize(e.dir));
            } else if (!boom) continue;
            else if (e.type == EV_KICK && e.b == p->id) lightFuse(w, p->id, FUSE_TIME, (uint16_t)e.a);
            else if (e.type == EV_FIRE && e.i != 9 && d < 1.1f) lightFuse(w, p->id, .7f, 0);
            else if (e.type == EV_EXPLOSION && e.b != p->id && d < std::min(BLAST_RADIUS, .6f + e.mag * .7f)) lightFuse(w, p->id, .08f + .06f * d, (uint16_t)e.a);
        }
    }
    for (Prop* p : live) if (!p->broken) {
        const bool boom = p->type == PROP_EXPLOSIVE;
        for (auto& s : w.st.projectiles) if (!s.stuckPiece && length(s.vel) > 15) {     // arrows
            Vector3 a = p->x.inv(s.prevX.pos) / p->scale, b = p->x.inv(s.x.pos) / p->scale, d = b - a;
            float den = d.x * d.x + d.z * d.z, t = den > 1e-8f ? saturate(-(a.x * d.x + a.z * d.z) / den) : 0; Vector3 c = a + d * t;
            if (hypotf(c.x, c.z) > .36f || fabsf(c.y) > .47f) continue;
            if (boom) lightFuse(w, p->id, .03f, s.owner); else if (weaponDef(s.def).projMass > .2f) breakBarrel(w, *p, normalize(s.vel));
            break;
        }
        if (!boom || p->broken) continue;
        for (auto& a : w.st.actors) if ((a.status & ST_BURN) && length(a.pos + UP * .7f - p->x.pos) < .95f) lightFuse(w, p->id, .7f, 0);
        if (w.arena()->id == ARENA_SMIA && p->x.pos.y < .32f && hypotf(p->x.pos.x, p->x.pos.z) > LAVA_R0) lightFuse(w, p->id, .3f, 0);
    }
    std::vector<std::pair<uint32_t, uint16_t>> now;
    for (auto it = m.fuse.begin(); it != m.fuse.end();) {
        const Prop* p = GameState::findIn(w.st.props, it->first);
        if (!p || p->broken) { it = m.fuse.erase(it); continue; }
        if ((it->second.t -= dt) <= 0) { now.push_back({it->first, it->second.by}); it = m.fuse.erase(it); continue; }
        if (m.ready(K_SPARK, p->id, 0, w.st.tick, 9)) w.emit({EV_FIRE, M_NONE, 9, 0, p->id, p->x.apply(Vector3{.12f, .52f, .05f} * p->scale), UP, {}, .35f});
        ++it;
    }
    for (auto [id, by] : now) explode(w, m, id, by);
}

void braziers(SimWorld& w, Memory& m, const Prop& p) {
    const Vector3 coals = p.x.apply(Vector3{0, .95f, 0} * p.scale), up = p.x.dir(UP);
    if (up.y > .9f) m.spilled[p.id] = false;
    if (up.y < .5f && !m.spilled[p.id]) {
        m.spilled[p.id] = true;
        Vector3 g = coals + Vector3{up.x, 0, up.z} * .35f; g.y = w.arena() ? arenaFloorHeight(*w.arena(), g.x, g.z) : 0;
        m.embers.push_back({g, 7});
    }
    for (auto& q : w.st.pieces) if (q.attached && length(q.x.pos - coals) < .40f * p.scale) burn(w, m, p.id, q.actor, q.x.pos, 2.5f);
}
void embers(SimWorld& w, Memory& m, float dt) {
    for (size_t k = 0; k < m.embers.size(); k++) {
        Embers& e = m.embers[k]; uint32_t id = 0x800000u + (uint32_t)k;
        if (m.ready(K_SPARK, id, 1, w.st.tick, 14)) { float a = w.st.tick * .7f; w.emit({EV_FIRE, M_NONE, 0, 0, id, e.pos + Vector3{sinf(a) * .55f, .05f, cosf(a) * .55f}, UP, {}, .5f}); }
        for (auto& a : w.st.actors) if (a.alive && fabsf(a.pos.y - e.pos.y) < .4f && hypotf(a.pos.x - e.pos.x, a.pos.z - e.pos.z) < .85f) burn(w, m, id, a.id, a.pos + Vector3{0, .2f, 0}, 1.5f);
        e.t -= dt;
    }
    std::erase_if(m.embers, [](const Embers& e) { return e.t <= 0; });
}

void lava(SimWorld& w, Memory& m) {
    auto in = [](Vector3 p, float y) { float r = hypotf(p.x, p.z); return r > LAVA_R0 + .02f && r < LAVA_R1 + .5f && p.y < y; };
    for (auto& a : w.st.actors) if (a.alive && in(a.pos, LAVA_Y * .45f) && m.ready(K_LAVA, a.id, 0, w.st.tick, 36)) {
        applyStatus(w, a.id, ST_BURN, 3.5f);
        for (PartId k : {P_FOOT_L, P_FOOT_R, P_SHIN_L, P_SHIN_R}) if (const Piece* q = w.st.piece(a.piece[k])) {
            Wound b; b.kind = Wound::BURN; b.dir = q->x.invDir(UP); b.depth = .02f; b.halfLen = .07f; b.tip = b.dir * -.05f;
            w.addWound(q->id, b);
        }
        w.emit({EV_FIRE, M_NONE, 1, a.id, 0, a.pos + Vector3{0, .1f, 0}, UP, {}, 1});
        w.shove(a.id, normalize(Vector3{-a.pos.x, 0, -a.pos.z}) * 3.4f);     // nobody stands still in it
    }
    for (auto& q : w.st.pieces) if (!q.attached && q.age < 12 && in(q.x.pos, LAVA_Y + .16f) && m.ready(K_SIZZLE, q.id, 0, w.st.tick, 40))
        w.emit({EV_FIRE, M_NONE, 0, 0, q.id, q.x.pos, UP, {}, .4f});
}
}  // namespace

void lightFuse(SimWorld& w, uint32_t prop, float seconds, uint16_t attacker) {
    const Prop* p = GameState::findIn(w.st.props, prop);
    if (!p || p->broken || p->type != PROP_EXPLOSIVE) return;
    auto& f = memoryOf(w).fuse; auto it = f.find(prop);
    if (it == f.end()) f[prop] = {seconds, attacker};
    else { it->second.t = std::min(it->second.t, seconds); if (attacker) it->second.by = attacker; }
}

void hazardStep(SimWorld& w, float dt) {
    if (!w.arena()) return;
    Memory& m = memoryOf(w);
    if (m.arena != w.arena() || w.st.tick < m.tick) m = {}, m.arena = w.arena();
    m.tick = w.st.tick;
    if (w.st.tick % 1200 == 0) std::erase_if(m.next, [&](auto& n) { return n.second < w.st.tick; });
    for (size_t k = 0; k < w.st.props.size(); k++) {
        const Prop p = w.st.props[k];           // a copy: cuts and blasts may touch the list
        if (p.broken) continue;
        if (p.type == PROP_PENDULUM) pendulum(w, m, p);
        if (p.type == PROP_SAW) saw(w, m, p);
        if (p.type == PROP_SPIKES) spikes(w, m, p);
        if (p.type == PROP_BRAZIER) braziers(w, m, p);
    }
    barrels(w, m, dt);
    embers(w, m, dt);
    if (w.arena()->id == ARENA_SMIA) lava(w, m);
}
