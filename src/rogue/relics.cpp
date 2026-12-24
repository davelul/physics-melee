#include "rogue/director_impl.h"
#include "rogue/meta.h"
// Reactions: what the simulation reports, and what the relics make of it.
using DI = Director::Impl;

namespace {
float pieceMass(const BodyDef& b, const Piece& p) {
    float whole = std::max(1e-6f, buildFlesh(b, p.part)->volume());
    return std::max(.05f, partInfo(b, p.part).mass * saturate((p.flesh ? p.flesh->volume() : whole) / whole));
}
bool isLimb(PartId p) { return p >= P_UARM_L; }
}  // namespace

int DI::slotOf(uint16_t actor) {
    if (actor) for (int s = 0; s < MAX_PLAYERS; s++) if (slot(s).connected && slot(s).actor == actor) return s;
    return -1;
}
void DI::bleed(uint16_t victim, float blood, int by) {
    Actor* a = st().actor(victim);
    if (!a || !a->alive) return;
    a->blood = std::max(0.f, a->blood - blood);
    if (by >= 0) if (auto* s = w->actorSim(victim)) s->lastHitBy = slot(by).actor;
}
void DI::shove(uint16_t actor, Vector3 v) {
    Actor* a = st().actor(actor);
    if (!a) return;
    for (uint32_t id : a->piece) if (Piece* p = st().piece(id)) w->impulse(id, p->x.pos, v * pieceMass(a->body, *p));
}
void DI::explode(Vector3 pos, float radius, float power, int by) {
    w->emit({EV_EXPLOSION, M_NONE, 0, by >= 0 ? slot(by).actor : 0u, 0, pos, {}, {}, radius});
    struct Hit { uint16_t id; bool player; };
    std::vector<Hit> hits;
    for (auto& a : st().actors) if (a.alive && !(a.status & ST_DOWN)) hits.push_back({a.id, a.team == TEAM_PLAYERS});
    for (auto h : hits) {
        Actor* a = st().actor(h.id);
        Vector3 c = a->pos + Vector3{0, a->body.height * .55f, 0};
        float d = length(c - pos), k = 1 - d / radius;
        if (k <= 0) continue;
        Vector3 out = normalize(c - pos + Vector3{0, .35f, 0});
        bleed(h.id, (h.player ? .22f : .7f) * power * k, h.player ? -1 : by);
        shove(h.id, out * (7 * k + 2));
        if (k > .25f) w->knockdown(h.id, 1 + k);
        if (h.player || k < .5f || !rng.chance(.35f + power * .5f)) continue;
        static constexpr PartId LIMBS[] = {P_UARM_L, P_UARM_R, P_LARM_L, P_LARM_R, P_SHIN_L, P_SHIN_R, P_THIGH_L, P_THIGH_R};
        uint32_t limb = st().actor(h.id)->piece[LIMBS[rng.i((int)std::size(LIMBS))]];
        if (limb) w->splitPiece(limb, normalize(Vector3{rng.range(-.4f, .4f), 1, rng.range(-.4f, .4f)}), rng.range(-.04f, .04f));
    }
    std::vector<std::pair<uint32_t, Vector3>> loose;
    for (auto& p : st().pieces) if (!p.attached) {
        float k = 1 - length(p.x.pos - pos) / radius;
        const Actor* a = st().actor(p.actor);
        if (k > 0) loose.push_back({p.id, normalize(p.x.pos - pos + Vector3{0, .3f, 0}) * (9 * k * pieceMass(a ? a->body : BodyDef{}, p))});
    }
    for (auto& [id, j] : loose) w->impulse(id, st().piece(id)->x.pos, j);
}

// ------------------------------------------------------------------------------- events
void DI::events() {
    auto& ev = st().events;
    if (handled > ev.size()) handled = 0;       // the app consumed them
    for (; handled < ev.size(); handled++) {
        const Event e = ev[handled];            // handlers emit, the vector may move
        switch (e.type) {
            case EV_CUT: case EV_STAB: case EV_CRUSH: {
                const Piece* p = st().piece(e.a);
                if (!p) break;
                uint16_t victim = p->actor;
                const Actor* v = st().actor(victim); ActorSim* vs = w->actorSim(victim);
                if (!v || !vs || !v->alive || !p->attached) break;
                calm = 0;
                int by = slotOf(vs->lastHitBy), me = slotOf(victim);
                if (by >= 0 && ex.count(victim)) { if (ex[victim].hitCd <= 0) onHit(by, victim, e); }
                else if (me >= 0 && relic(me, RL_THORNS) && px[me].thornCd <= 0) {
                    uint16_t foe = vs->lastHitBy;
                    Actor* f = st().actor(foe);
                    if (!f || !f->alive || f->team == TEAM_PLAYERS || length(f->pos - v->pos) > 2.4f) break;
                    int n = relic(me, RL_THORNS);
                    px[me].thornCd = .4f;
                    static constexpr PartId AT[] = {P_CHEST, P_BELLY, P_LARM_R, P_LARM_L, P_THIGH_L, P_THIGH_R};
                    if (Piece* q = st().piece(f->piece[AT[rng.i((int)std::size(AT))]])) {
                        Vector3 d = normalize(q->x.pos - v->pos - Vector3{0, 1, 0}), l = q->x.invDir(d);
                        Wound wd; wd.kind = Wound::STAB; wd.dir = l; wd.tip = l * -.02f; wd.depth = .06f; wd.width = .008f;
                        uint32_t id = q->id; Vector3 at = q->x.pos;
                        w->addWound(id, wd);
                        w->impulse(id, at, d * 20);
                        w->emit({EV_STAB, M_MUSCLE, 0, id, 0, at, d * 4, {}, 30});
                    }
                    bleed(foe, .035f * n, me);
                }
                break;
            }
            case EV_DISMEMBER: onDismember((uint16_t)e.a, e); break;
            case EV_BONE_BREAK: {
                const Piece* p = st().piece(e.a);
                auto* s = p ? w->actorSim(p->actor) : nullptr;
                int by = s ? slotOf(s->lastHitBy) : -1;
                if (by >= 0 && ex.count(p->actor) && relic(by, RL_RATTLE_BONES)) w->knockdown(p->actor, 1.8f);
                break;
            }
            case EV_ARMOR_BREAK: {
                const Piece* p = st().piece(e.a);
                auto* s = p ? w->actorSim(p->actor) : nullptr;
                int by = s ? slotOf(s->lastHitBy) : -1;
                if (by < 0 || !ex.count(p->actor)) break;
                crowd(.35f);
                int n = relic(by, RL_RUST);
                if (!n) break;
                uint16_t owner = p->actor;
                w->emit({EV_EXPLOSION, e.mat, 1, slot(by).actor, 0, e.pos, {}, {}, 1.2f});
                for (auto& [id, x] : ex) {
                    Actor* a = st().actor(id);
                    if (!a || x.dead || id == owner || length(a->pos + Vector3{0, 1.1f, 0} - e.pos) > 2.8f) continue;
                    if (Piece* q = st().piece(a->piece[rng.chance(.5f) ? P_CHEST : P_BELLY])) {
                        Vector3 d = normalize(q->x.pos - e.pos), l = q->x.invDir(d);
                        Wound wd; wd.kind = Wound::STAB; wd.dir = l; wd.tip = l * -.03f; wd.depth = .05f; wd.width = .012f;
                        w->addWound(q->id, wd); w->impulse(q->id, q->x.pos, d * 35);
                    }
                    bleed(id, .07f * n, by);
                }
                break;
            }
            case EV_KICK: {
                int by = slotOf((uint16_t)e.a), n = by >= 0 ? relic(by, RL_IRON_BOOTS) : 0;
                Actor* me = n ? st().actor(e.a) : nullptr;
                if (!me) break;
                Vector3 f = yawForward(me->yaw), at = me->pos;
                for (auto& [id, x] : ex) {
                    Actor* a = st().actor(id);
                    if (!a || x.dead) continue;
                    Vector3 d = a->pos - at; d.y = 0;
                    if (length(d) > 1.7f || dot(normalize(d), f) < .4f) continue;
                    if (auto* s = w->actorSim(id)) s->lastHitBy = slot(by).actor;
                    shove(id, f * (x.boss ? 2.5f : 5.f + 2 * n) + Vector3{0, 2.2f, 0});
                    w->knockdown(id, x.boss ? .6f : 1.5f);
                }
                break;
            }
            case EV_DEATH:
                if (auto it = ex.find((uint16_t)e.a); it != ex.end() && !it->second.dead) { it->second.killer = (uint16_t)e.b; it->second.cause = e.i; }
                break;
            default: break;
        }
    }
}

void DI::onHit(int s, uint16_t victim, const Event& e) {
    EnemyX& x = ex[victim];
    x.hitCd = .3f;
    px[s].hits++;
    Actor* v = st().actor(victim);
    const Vector3 dir = normalize(e.dir, yawForward(st().actor(slot(s).actor)->yaw)), at = v->pos;
    bool blade = e.type != EV_CRUSH;
    if (int n = relic(s, RL_VENOM); n && blade) { x.poison = 5; x.poisonBy = (int8_t)s; }
    if (int n = relic(s, RL_EMBER); n && rng.chance(.18f * n)) { x.burn = 4; x.burnBy = (int8_t)s; }
    if (int n = relic(s, RL_FROST); n && rng.chance(.15f * n)) x.frost = x.boss ? 1.2f : 2.8f;
    if (int n = relic(s, RL_CHAIN_LIGHTNING); n && rng.chance(.25f * n)) {
        uint16_t next = 0; float best = 4.5f;
        for (auto& [id, o] : ex) if (!o.dead && id != victim) if (Actor* a = st().actor(id)) if (float d = length(a->pos - at); d < best) { best = d; next = id; }
        if (next) {
            Vector3 c = st().actor(next)->pos + Vector3{0, 1.2f, 0};
            for (int k = 1; k <= 4; k++) w->emit({EV_FIRE, M_NONE, 2, next, 0, lerp(e.pos, c, k / 4.f), normalize(c - e.pos), {}, .4f});
            ex[next].stun = 1.4f;
            bleed(next, .06f, s);
        }
    }
    int n = relic(s, RL_THIRD_BLOW);
    if (!n || px[s].hits % 3) return;
    Piece* p = st().piece(e.a);
    if (!p) return;
    const uint32_t pid = p->id; const PartId part = p->part;
    Mat plate = p->armor ? armorDef(p->armor).mat : M_NONE;
    Vector3 ld = p->x.invDir(dir), ln = p->x.invDir(normalize(e.n, {0, 1, 0})), lp = p->x.inv(e.pos);
    w->emit({EV_CLASH, M_GOLD, 1, st().actor(slot(s).actor)->weapon[0], 0, e.pos, dir, {}, 120});
    crowd(.4f);
    if (blade && (isLimb(part) || (part == P_HEAD && n > 1 && !x.boss)) && !matIsMetal(plate) && w->splitPiece(pid, ln, dot(ln, lp))) return;
    Wound wd;
    wd.kind = blade ? Wound::GASH : Wound::CRUSH; wd.dir = ld; wd.edge = normalize(cross(ln, ld), {0, 1, 0});
    wd.depth = .07f + .03f * n; wd.tip = lp + ld * wd.depth; wd.halfLen = blade ? .1f : .06f; wd.width = .02f;
    w->addWound(pid, wd);
    w->impulse(pid, e.pos, dir * 60);
    if (part == P_BELLY && blade) w->emit({EV_ORGAN_SPILL, M_NONE, M_GUT, pid, 0, e.pos, dir, {}, 1});
    bleed(victim, (x.boss ? .06f : .13f) * n, s);
}
void DI::onDismember(uint16_t victim, const Event& e) {
    Actor* v = st().actor(victim);
    if (!v || e.i < 0 || e.i >= PART_COUNT || v->piece[e.i]) return;                    // a slice, but the part is still there
    if (std::find(roots.begin(), roots.end(), e.b) != roots.end()) return;              // one event per part, one reward per chunk
    roots.push_back(e.b);
    if (roots.size() > 32) roots.erase(roots.begin());
    auto it = ex.find(victim);
    ActorSim* vs = w->actorSim(victim);
    if (it == ex.end() || !vs || (it->second.dead && it->second.deadT > .3f)) return;
    int s = slotOf(vs->lastHitBy);
    if (s < 0) return;
    auto& p = slot(s); auto& x = px[s];
    const uint32_t group = limbGroup((PartId)e.i);
    p.dismembers++; x.limbs++; x.variety |= group;
    p.comboTime = std::max(p.comboTime, 4.f);
    if (!it->second.dummy) { setGold(s, 1); profile().dismembers++; }
    crowd(group == HEAD_BIT ? .7f : .35f);
    float drink = .06f * relic(s, RL_BUTCHER_THUMB) + (setCount(s, 1) >= armorSets()[1].need ? .05f : 0);
    if (drink > 0) heal(s, drink);
    if (group != HEAD_BIT) return;
    if (int n = relic(s, RL_HEADHUNTER)) { slowmo(.25f, .45f); if (!it->second.dummy) setGold(s, 6 * n); }
    if (int n = relic(s, RL_POWDER_SKULL)) fuses.push_back({e.b, 1.1f, s, n});
}

// ------------------------------------------------------------------------------- every tick
void DI::projectiles() {
    const uint32_t seen = lastProjectile;
    int fired[MAX_PLAYERS]{};
    std::vector<Projectile> fresh;
    for (auto& p : st().projectiles) if (p.id > seen) { lastProjectile = std::max(lastProjectile, p.id); if (int s = slotOf(p.owner); s >= 0) { fired[s]++; fresh.push_back(p); } }
    for (int s = 0; s < MAX_PLAYERS; s++) {     // the damage code may already have taken the arrow from the quiver
        auto& p = slot(s);
        if (fired[s] && p.arrows >= px[s].arrowsSeen) p.arrows = std::max(0, p.arrows - fired[s]);
        px[s].arrowsSeen = p.arrows;
    }
    for (auto& f : fresh) {
        int n = relic(slotOf(f.owner), RL_SPLIT_ARROW);
        for (int k = 1; k <= n; k++) for (float side : {-1.f, 1.f}) {
            uint32_t id = w->spawnProjectile(f.def, f.owner, f.x.pos, Vector3RotateByQuaternion(f.vel, quatYaw(side * k * .085f)));
            lastProjectile = std::max(lastProjectile, id);
        }
    }
    for (int s = 0; s < MAX_PLAYERS; s++) {
        int n = relic(s, RL_WIND_CLOAK);
        Actor* a = n ? st().actor(slot(s).actor) : nullptr;
        if (!a) continue;
        Vector3 c = a->pos + Vector3{0, a->body.height * .6f, 0};
        for (auto& p : st().projectiles) {
            const Actor* o = st().actor(p.owner);
            float speed = length(p.vel);
            if (p.stuckPiece || speed < 6 || (o && o->team == a->team)) continue;
            Vector3 d = c - p.x.pos; float l = length(d);
            if (l > 3.f + 1.5f * n || dot(d, p.vel) <= 0) continue;
            Vector3 side = normalize(cross(p.vel, Vector3{0, 1, 0}));
            if (dot(side, d) > 0) side = Vector3Negate(side);        // away from the body, whichever side is closer
            p.vel = normalize(p.vel + (side * 1.f + Vector3{0, .35f, 0}) * (speed * SIM_DT * (18.f + 9 * n))) * speed;
            p.x.rot = quatFromUpSide(p.vel, {0, 1, 0});
        }
    }
}
void DI::shadowEdge(int s, float dt) {
    auto& x = px[s];
    int n = relic(s, RL_SHADOW_EDGE);
    if (s == 0) std::erase_if(shadowCd, [&](auto& k) { return (k.second -= dt) <= 0; });
    Actor* a = n ? st().actor(slot(s).actor) : nullptr;
    WeaponEntity* e = a ? st().weapon(a->weapon[0] ? a->weapon[0] : a->weapon[1]) : nullptr;
    bool sharp = false;
    if (e) for (auto& z : weaponDef(e->def).zones) sharp |= z.type == Z_EDGE;
    if (!sharp) { x.tipValid = false; return; }
    const float len = weaponDef(e->def).length, reach = .35f * n;
    const Vector3 axis = e->x.dir({0, 1, 0}), tip = e->x.apply({0, len, 0}), vel = (tip - x.tip) / dt;
    const bool ok = x.tipValid; const float speed = length(vel); const uint32_t wid = e->id;
    x.tip = tip; x.tipValid = true;
    if (!ok || speed < 8 || speed > 80) return;
    const Vector3 n3 = normalize(cross(axis, vel));
    struct Hit { uint32_t piece; uint16_t actor; Vector3 at; };
    std::vector<Hit> hits;
    for (auto& [id, en] : ex) {
        Actor* o = st().actor(id);
        if (!o || en.dead || length(o->pos - a->pos) > len + reach + 1.6f) continue;
        for (uint32_t pc : o->piece) {
            Piece* p = st().piece(pc);
            if (!p || shadowCd.count((uint64_t)s << 32 | id) || length(p->x.pos - tip) > reach + .45f) continue;
            for (int k = 1; k <= 5; k++) {
                Vector3 q = tip + axis * (reach * k / 5);
                if (!insidePiece(o->body, *p, p->x.inv(q))) continue;
                hits.push_back({pc, id, q});
                shadowCd[(uint64_t)s << 32 | id] = .4f;
                break;
            }
        }
    }
    for (auto& h : hits) {
        Piece* p = st().piece(h.piece); Actor* o = st().actor(h.actor);
        if (!p || !o) continue;
        Vector3 ln = p->x.invDir(n3), lp = p->x.inv(h.at), ld = p->x.invDir(normalize(vel));
        bool plate = p->armor && matIsMetal(armorDef(p->armor).mat);
        if (auto* vs = w->actorSim(h.actor)) vs->lastHitBy = slot(s).actor;
        w->emit({EV_CUT, tissueAt(o->body, p->part, lp), 0, h.piece, wid, h.at, vel, n3, 6 * speed});
        if (plate) continue;
        if (isLimb(p->part) && speed > 13 && w->splitPiece(h.piece, ln, dot(ln, lp))) continue;
        Wound wd; wd.kind = Wound::GASH; wd.dir = ld; wd.edge = normalize(p->x.invDir(axis)); wd.depth = .05f; wd.tip = lp; wd.halfLen = .08f; wd.width = .012f;
        w->addWound(h.piece, wd);
        w->impulse(h.piece, h.at, normalize(vel) * 14);
        bleed(h.actor, .05f, s);
    }
}
void DI::relicTick(int s, float dt) {
    auto& p = slot(s); auto& x = px[s];
    x.thornCd -= dt; x.rollCd -= dt;
    if (p.comboTime > 0 && (p.comboTime -= dt) <= 0) { p.comboTime = 0; p.combo = 0; x.variety = 0; }
    if (s == 0) {        // shared work, once per tick
        for (size_t k = 0; k < fuses.size();) {
            Fuse f = fuses[k];
            Piece* q = st().piece(f.piece);
            if (!q) { fuses.erase(fuses.begin() + k); continue; }
            if ((int)(f.t * 10) != (int)((f.t - dt) * 10)) w->emit({EV_FIRE, M_NONE, 1, 0, f.piece, q->x.pos + Vector3{0, .1f, 0}, {0, 1, 0}, {}, .3f});
            if ((fuses[k].t -= dt) > 0) { k++; continue; }
            fuses.erase(fuses.begin() + k);
            Vector3 at = q->x.pos;
            uint32_t half = w->splitPiece(f.piece, rng.unit(), 0);
            w->splitPiece(f.piece, rng.unit(), 0);
            if (half) w->splitPiece(half, rng.unit(), 0);
            w->emit({EV_ORGAN_SPILL, M_NONE, M_BRAIN, f.piece, 0, at, {0, 3, 0}, {}, 1});
            explode(at, 2.2f + .5f * f.stacks, .4f + .2f * f.stacks, f.slot);
        }
        for (size_t k = 0; k < missiles.size();) {
            Missile& m = missiles[k];
            Piece* q = st().piece(m.piece);
            m.t -= dt;
            bool done = !q || m.t <= 0;
            if (!done) for (auto& [id, e] : ex) {
                Actor* a = st().actor(id); Piece* c = a ? st().piece(a->piece[P_CHEST]) : nullptr;
                if (e.dead || !c || length(c->x.pos - q->x.pos) > .5f * a->body.height / 1.8f + .1f) continue;
                Vector3 v = q->vel;
                w->emit({EV_BODYFALL, M_NONE, 0, id, m.piece, q->x.pos, v, {}, 1});
                shove(id, v * (e.boss ? .1f : .3f));
                w->knockdown(id, e.boss ? .5f : 1.2f);
                bleed(id, .05f + .03f * relic(m.slot, RL_CORPSE_THROWER), m.slot);
                done = true;
                break;
            }
            if (done) missiles.erase(missiles.begin() + k); else k++;
        }
    }
    if (x.life == Life::UP) shadowEdge(s, dt); else x.tipValid = false;
    Actor* a = st().actor(p.actor); ActorSim* as = w->actorSim(p.actor);
    if (!a || !as || x.life != Life::UP) return;
    const Vector3 me = a->pos;
    auto around = [&](float r, auto&& f) { for (auto& [id, e] : ex) if (Actor* o = st().actor(id); o && !e.dead && length(o->pos - me) < r) f(id, e, normalize(Vector3{o->pos.x - me.x, 0, o->pos.z - me.z}, {0, 0, 1})); };
    if (int n = relic(s, RL_GRAVITY)) {
        if (!as->grounded) x.airT += dt;
        else {
            if (x.airT > .4f && as->knock <= 0) {
                w->emit({EV_EXPLOSION, M_STONE, 1, a->id, 0, me, {0, 1, 0}, {}, 2.4f + .8f * n});
                around(2.4f + .8f * n, [&](uint16_t id, EnemyX& e, Vector3 d) {
                    if (auto* o = w->actorSim(id)) o->lastHitBy = a->id;
                    shove(id, d * 2 + Vector3{0, 3, 0}); w->knockdown(id, e.boss ? .6f : 1.6f);
                });
            }
            x.airT = 0;
        }
    }
    if (int n = relic(s, RL_THUNDER_ROLL); n && x.rollCd <= 0 && (as->dodge > 0 || (as->intent.buttons & B_DODGE))) {
        x.rollCd = .9f;
        around(1.7f + .3f * n, [&](uint16_t id, EnemyX& e, Vector3 d) { shove(id, d * (e.boss ? 2.f : 3.5f + n) + Vector3{0, 1.5f, 0}); w->knockdown(id, e.boss ? .3f : .5f + .4f * n); });
    }
    if (run().phase != RP_FIGHT) return;
    if (int n = relic(s, RL_DOOM_BELL); n && (x.bellT -= dt) <= 0) {
        x.bellT = 18.f / n;
        w->emit({EV_CLASH, M_GOLD, 2, a->weapon[0], 0, me + Vector3{0, 1.6f, 0}, {}, {}, 400});
        around(8, [&](uint16_t, EnemyX& e, Vector3) { e.stun = e.boss ? 1.2f : 2.6f; });
    }
    if (int n = relic(s, RL_CORPSE_THROWER); n && (x.throwT -= dt) <= 0) {
        x.throwT = .3f;
        const Piece* best = nullptr; float bd = 4.5f;
        for (auto& q : st().pieces) if (!q.attached && q.age > .8f && q.part != P_CHEST && q.part != P_PELVIS) if (float d = length(q.x.pos - me); d < bd) { bd = d; best = &q; }
        Vector3 goal{}; uint16_t foe = 0; float fd = 9;
        for (auto& [id, e] : ex) if (Actor* o = st().actor(id); o && !e.dead) if (float d = length(o->pos - me); d < fd) { fd = d; foe = id; goal = o->pos + Vector3{0, o->body.height * .7f, 0}; }
        if (!best || !foe) return;
        const Actor* owner = st().actor(best->actor);
        Vector3 d = goal - best->x.pos; float t = std::max(.12f, length(d) / 12);
        Vector3 v = d / t + Vector3{0, 5.5f * t, 0} - best->vel;
        uint32_t id = best->id;
        w->impulse(id, best->x.pos + Vector3{0, .03f, 0}, v * pieceMass(owner ? owner->body : BodyDef{}, *best));
        missiles.push_back({id, foe, 1.2f, s});
        x.throwT = 2.4f / n;
    }
}
