// Slow part of the enemy AI: perception, nerves, turn taking and where to go. Runs at ~16 Hz per enemy.
#include "sim/ai_brain.h"
#include <vector>

namespace {
const Actor* pickTarget(AiState& S, const SimWorld& w, Brain& b, const Actor& a) {
    const Actor* best = nullptr; float bs = 1e9f;
    for (auto& e : w.st.actors) {
        if (!e.alive || e.team == a.team) continue;
        float s = length(e.pos - a.pos);
        if (e.status & ST_DOWN) s += 60;
        if (e.id == b.target) s -= 1.2f;
        if (e.id == b.grudge && b.grudgeT > 0) s -= 3.f;
        for (auto& [id, o] : S.brains) if (id != a.id && o.target == e.id && o.token) s += .8f;
        if (s < bs) bs = s, best = &e;
    }
    return best;
}

void witness(AiState& S, SimWorld& w, const Actor& victim, float horror) {
    for (auto& a : w.st.actors) {
        auto it = S.brains.find(a.id);
        if (it == S.brains.end() || !a.alive || a.id == victim.id) continue;
        Brain& b = it->second;
        float d = length(a.pos - victim.pos);
        if (d > 8) continue;
        float k = horror * (1 - d / 12);
        if (victim.team != a.team) { b.morale = std::min(1.f, b.morale + k * .5f); continue; }   // blood in the water
        if (b.kind == AK_FANATIC) { b.pauseUntil = 0; continue; }                                 // finds it inspiring
        b.morale -= k * (1.1f - styleOf(b.kind).courage);
    }
}

// Someone on our side standing between us and the target?
bool friendInWay(const SimWorld& w, const Actor& a, Vector3 to, float upTo, float wide) {
    Vector3 d = flat(to - a.pos); float l = std::min(length(d), upTo); d = normalize(d);
    for (auto& f : w.st.actors) {
        if (f.id == a.id || !f.alive || f.team != a.team || (f.status & ST_KNOCKED)) continue;
        Vector3 r = flat(f.pos - a.pos); float along = dot(r, d);
        if (along > .1f && along < l && length(r - d * along) < wide) return true;
    }
    return false;
}

uint32_t findWeapon(const AiState& S, const SimWorld& w, const Brain& b, const Actor& a) {
    uint32_t best = 0; float bs = 7.5f;
    for (auto& e : w.st.weapons) {
        if (e.holder || e.durability <= 0) continue;
        const WeaponDef& d = weaponDef(e.def);
        if (d.cls == WC_SHIELD || (isRanged(e.def) && b.kind != AK_ARCHER)) continue;
        if (fabsf(e.x.pos.y - a.pos.y) > 1.2f) continue;
        float s = length(flat(e.x.pos - a.pos)) + (d.twoHanded && b.arms < 2 ? 2.f : 0.f);
        if (s > bs || S.world.nearHazard(e.x.pos, .2f)) continue;
        bool taken = false;
        for (auto& [id, o] : S.brains) taken |= id != a.id && o.fetch == e.id;
        if (!taken) bs = s, best = e.id;
    }
    return best;
}
void setMode(Brain& b, AiMode m) { if (b.mode != m) { b.mode = m; b.modeT = 0; } }

void beginSwing(AiState& S, const SimWorld& w, Brain& b, const Actor& a, const Actor& t, SwingKind last, bool quick) {
    const Style& st = styleOf(b.kind);
    float skill = b.skill;
    SwingReq r;
    r.part = chooseTargetPart(b.rng, w.st, t, skill, st.parts);
    bool low = lyingLow(w.st, t, a.pos.y);
    if (low) r.part = nearestPart(w.st, t, a.pos);
    r.kind = low ? SW_OVERHEAD : quick && last < SW_KIND_COUNT ? chained(last, b.rng) : chooseSwing(b.rng, b.cls, r.part, last);
    const WeaponEntity* e = b.hand >= 0 ? w.st.weapon(a.weapon[b.hand]) : nullptr;
    bool canStab = !e;
    if (e) for (auto& z : weaponDef(e->def).zones) canStab |= z.type == Z_POINT && z.b.y > .3f * weaponDef(e->def).length && fabsf(z.b.y - z.a.y) > .05f;
    if (r.kind == SW_THRUST && !canStab) r.kind = SW_OVERHEAD;
    if (r.kind == SW_THRUST && r.part != P_HEAD) r.part = b.rng.chance(.6f) ? P_BELLY : P_CHEST;
    if (b.shield >= 0 && b.kind == AK_SHIELDBEARER && b.rng.chance(.35f) && length(t.pos - a.pos) < 1.3f) r.kind = SW_BASH;
    float tempo = .7f + .3f * S.difficulty;
    float tele = Lerp(.78f, .42f, skill) * st.windup * b.mass / tempo;
    if (b.desperate || b.morale < .3f) tele *= .8f;
    if (quick) tele *= .5f;
    if (b.phase > 1) tele *= .85f;
    r.windup = std::max(quick ? .16f : .3f, tele);
    r.strike = .13f + .05f * b.mass;
    r.recover = Lerp(.5f, .25f, skill) * b.mass;
    float sloppy = Lerp(.28f, .04f, skill) * (b.morale < .4f || b.desperate ? 1.6f : 1.f) * (a.status & ST_BLIND ? 3.f : 1.f);
    r.error = {b.rng.range(-sloppy, sloppy), b.rng.range(-sloppy, sloppy)};
    r.power = a.stamina > .35f && b.rng.chance(st.power + (b.desperate ? .3f : 0.f));
    r.feint = !quick && b.rng.chance(st.feint);
    b.sw.start(r);
    S.nextStrike[t.id] = w.st.time + Lerp(.55f, .25f, saturate(S.difficulty - .5f));
}
}  // namespace

void aiGroup(AiState& S, SimWorld& w, float dt) {
    S.world.refresh(w.st);
    if (S.navTurn++ % 5 == 0) S.nav.updateProps(S.world);
    else {                                                      // one target's distance field per call
        const Actor* pick = nullptr; int n = 0;
        for (auto& a : w.st.actors) if (a.alive) for (auto& [id, b] : S.brains) if (b.target == a.id) { n++; break; }
        if (n) { int k = S.navTurn % n; for (auto& a : w.st.actors) if (a.alive) for (auto& [id, b] : S.brains) if (b.target == a.id) { if (k-- == 0) pick = &a; break; } }
        if (pick) S.nav.aim(pick->id, pick->pos);
    }
    std::erase_if(S.brains, [&](auto& k) { const Actor* a = w.st.actor(k.first); return !a || !a->alive; });
    // Deaths and lost limbs are polled: the event list may be cleared by the presentation at any time.
    for (auto& a : w.st.actors) {
        uint16_t lost = 0;
        for (int k = 0; k < PART_COUNT; k++) if (!a.piece[k]) lost |= 1u << k;
        auto [it, fresh] = S.seen.try_emplace(a.id, Seen{a.alive, lost});
        if (fresh) continue;
        Seen& s = it->second;
        uint16_t gone = lost & ~s.lost;
        float horror = 0;
        if (s.alive && !a.alive) horror += .28f;
        if (gone) horror += gone & (1u << P_HEAD | 1u << P_BELLY) ? .3f : .16f;
        if (horror > 0) witness(S, w, a, horror);
        if (gone && a.alive) if (auto b = S.brains.find(a.id); b != S.brains.end()) b->second.morale -= .6f * (1.15f - styleOf(b->second.kind).courage);
        s = {a.alive, lost};
    }
    std::erase_if(S.seen, [&](auto& k) { return !w.st.actor(k.first); });

    // Attack tokens
    S.fighters = 0;
    for (auto& a : w.st.actors) if (S.brains.count(a.id)) S.fighters++;
    for (auto& t : w.st.actors) {
        if (!t.alive) continue;
        int held = 0, waiting = 0;
        for (auto& [id, b] : S.brains) {
            if (b.target != t.id) continue;
            b.tokenCd -= dt;
            const Actor* a = w.st.actor(id);
            bool wants = b.mode == MD_ENGAGE || b.mode == MD_RING;
            float d = length(a->pos - t.pos);
            if (b.token) {
                b.tokenT -= dt;
                bool busy = b.sw.active() || b.sp != SP_NONE;
                if (!wants || (!busy && (b.tokenT <= 0 || d > b.reach + 5))) { b.token = false; b.tokenCd = b.rng.range(.6f, 1.6f); b.waitT = 0; }
                else held++;
            } else if (wants) { waiting++; b.waitT += dt; }
        }
        int slots = 1 + (waiting + held >= 3) + (S.difficulty >= 1.2f && waiting + held >= 5) + (S.difficulty >= 1.7f && waiting + held >= 7);
        if (t.player < 0) slots = std::max(slots, 2);
        while (held < slots) {
            Brain* best = nullptr; float bs = 1e9f;
            for (auto& [id, b] : S.brains) {
                if (b.target != t.id || b.token || b.tokenCd > 0 || (b.mode != MD_ENGAGE && b.mode != MD_RING)) continue;
                const Actor* a = w.st.actor(id);
                float s = length(a->pos - t.pos) - b.waitT * .8f - styleOf(b.kind).aggression * 2;
                if (friendInWay(w, *a, t.pos, 9, .4f)) s += 2.5f;
                if (s < bs) bs = s, best = &b;
            }
            if (!best) break;
            best->token = true; best->tokenT = best->rng.range(3.f, 5.f) + styleOf(best->kind).aggression * 2; held++;
        }
    }
}

void aiThink(AiState& S, SimWorld& w, Brain& b, Actor& a, float dt) {
    const Style& st = styleOf(b.kind);
    GameState& gs = w.st;
    double now = gs.time;
    b.modeT += dt; b.retargetT -= dt; b.grudgeT -= dt;

    // ---- body
    b.hand = strikingHand(gs, a); b.shield = shieldHand(gs, a);
    b.arms = armWorks(a, 0) + armWorks(a, 1); b.legs = legsWorking(a);
    b.low = partPos(gs, a, P_CHEST).y - a.pos.y < .6f * a.body.height / 1.8f;
    const WeaponEntity* we = b.hand >= 0 ? gs.weapon(a.weapon[b.hand]) : nullptr;
    const WeaponDef& wd = weaponDef(we ? we->def : (uint16_t)0);
    b.cls = wd.cls; b.mass = swingMass(wd);
    if (!b.sw.active() || b.modeT < .1f) { b.reach = weaponReach(gs, a, b.hand, b.cls == WC_SPEAR); b.range = strikeRange(gs, a, b.hand); }

    // ---- target
    ActorSim* as = w.actorSim(a.id);
    if (as && as->lastHitBy && as->lastHitBy != a.id && a.hp < b.lastHp - .01f) { b.grudge = as->lastHitBy; b.grudgeT = 5; b.retargetT = 0; }
    if (a.hp < b.lastHp - .02f) b.morale -= (b.lastHp - a.hp) * .5f * (1.1f - st.courage);
    b.lastHp = a.hp; b.lastBlood = a.blood;
    const Actor* t = gs.actor(b.target);
    if (!t || !t->alive || t->team == a.team || (t->status & ST_DOWN) || b.retargetT <= 0) {
        t = pickTarget(S, w, b, a);
        uint16_t id = t ? t->id : 0;
        if (id != b.target) { b.token = false; b.target = id; }
        b.retargetT = b.rng.range(.6f, 1.2f);
    }
    Vector3 to = t ? flat(t->pos - a.pos) : Vector3{}, u = normalize(to, yawForward(a.yaw));
    float d = length(to);
    Vector3 side = {-u.z, 0, u.x};    // the attacker's right when facing the target
    if ((b.strafeT -= dt) <= 0) { b.strafeT = b.rng.range(.9f, 2.4f); if (b.rng.chance(.45f)) b.strafe = -b.strafe; }

    // ---- boss phases
    bool armGone = !a.piece[P_UARM_L] || !a.piece[P_UARM_R] || !a.piece[P_LARM_L] || !a.piece[P_LARM_R] || !a.piece[P_HAND_L] || !a.piece[P_HAND_R];
    auto enrage = [&](float speed, float force) {
        b.phase++; a.status |= ST_ENRAGED; b.spReady = now + .4;
        if (as) { as->moveSpeed *= speed; as->weaponForce *= force; }
        w.emit({EV_PAIN, M_NONE, 0, a.id, 0, partPos(gs, a, P_HEAD), {}, {}, 1});
    };
    if (b.kind == AK_BOSS_BUTCHER && b.phase == 1 && (armGone || a.hp < .45f)) enrage(1.35f, 1.25f);
    if (b.kind == AK_BOSS_TWINBLADE && b.phase == 1 && (armGone || a.hp < .55f)) enrage(1.15f, 1.1f);
    if (b.kind == AK_BOSS_KING && ((b.phase == 1 && a.hp < .65f) || (b.phase == 2 && (armGone || a.hp < .35f)))) enrage(1.2f, 1.12f);

    // ---- nerves
    bool alone = S.fighters <= 2;
    if (b.mode != MD_FLEE && b.mode != MD_COWER) b.morale = std::min(1.f, b.morale + dt * .02f);
    bool dying = a.blood < .55f && (a.status & ST_BLEED);
    b.panicT -= dt;

    // ---- what to do
    b.sprint = false;
    Vector3 want{}; float speed = 1;
    const bool prey = t && lyingLow(gs, *t, a.pos.y);
    if (prey && !b.sw.active()) if (uint32_t key = we ? we->id : 0; key != b.lowFor) { b.lowFor = key; b.lowRange = groundRange(gs, a, b.hand, b.lowGap); }
    if (!prey) b.lowSwings = 0;
    const bool boots = prey && b.legs == 2 && !b.low && (b.hand < 0 || b.lowGap > .14f || b.lowSwings >= 2);    // no blade that gets down there, or two tries were enough
    const float ideal = boots ? .4f : prey && !b.low ? b.lowRange : std::max(.55f, b.range + b.sw.rangeBias);
    bool shooter = b.hand >= 0 && weaponDef(we->def).projSpeed > 0 && (isRanged(we->def) || d > 3.5f);
    bool unarmed = b.hand < 0;

    if (!t) setMode(b, MD_IDLE);
    else if (t->status & ST_DOWN) setMode(b, MD_CHEER);
    else if (a.status & ST_BLIND) setMode(b, MD_WANDER);
    else if (b.legs == 0 || (b.legs == 1 && b.low)) setMode(b, MD_CRAWL);
    else {
        bool brave = st.courage >= .95f;
        if (!brave && !b.desperate && b.panicT <= 0 && b.morale < .25f && b.mode != MD_FLEE && b.mode != MD_COWER) {
            if (alone) { b.desperate = true; b.morale = .5f; }
            else setMode(b, b.kind == AK_PEASANT && b.rng.chance(.35f) ? MD_COWER : MD_FLEE);
        }
        if (dying && !brave && !b.desperate && b.mode != MD_LIMP) {   // last stand or crawl away to bleed in peace
            if (b.rng.chance(.5f) || alone) b.desperate = true; else setMode(b, MD_LIMP);
        }
        bool running = b.mode == MD_FLEE || b.mode == MD_COWER || b.mode == MD_LIMP;
        if (running) {
            float limit = b.mode == MD_COWER ? 2.6f : b.mode == MD_LIMP ? 6.f : 4.f;
            bool cornered = b.mode != MD_COWER && b.modeT > .8f && b.stuckT > .5f && d < 3;
            if (b.modeT > limit || cornered || alone) { b.desperate = true; b.morale = std::max(b.morale, .55f); b.panicT = 6; running = false; }
        }
        if (!running) {
            if (unarmed && b.arms > 0 && now > b.fetchAgain) {
                const WeaponEntity* f = gs.weapon(b.fetch);
                if (!f || f->holder) { b.fetch = findWeapon(S, w, b, a); b.fetchT = 0; if (!b.fetch) b.fetchAgain = now + 1; }
            } else if (!unarmed) b.fetch = 0;
            if (unarmed && b.fetch) setMode(b, MD_FETCH);
            else if (shooter) setMode(b, MD_SHOOT);
            else if (b.token) setMode(b, MD_ENGAGE);
            else if (b.mode != MD_RING) setMode(b, MD_RING);
        }
    }

    bool swinging = b.sw.active();
    auto mayStrike = [&] { return !swinging && b.sp == SP_NONE && now >= b.pauseUntil && !b.parry.holding(now) && now >= S.nextStrike[t->id]; };
    auto keep = [&](float dist, float slack) {   // walk to a distance
        float e = d - dist;
        want += u * std::clamp(e / slack, -1.f, 1.f);
    };
    switch (b.mode) {
        case MD_IDLE: break;
        case MD_CHEER:    // nobody left standing nearby: gloat, do not butcher the fallen
            keep(2.6f + .3f * (a.id % 4), 1); want += side * (b.strafe * .35f); speed = .5f;
            break;
        case MD_WANDER: {
            if (b.modeT > .6f && b.rng.chance(.08f)) b.detour = yawForward(b.rng.range(-PI, PI));
            want = b.detour; speed = .45f;
            if (d < b.reach + .8f && mayStrike() && b.rng.chance(.3f)) beginSwing(S, w, b, a, *t, SW_KIND_COUNT, true);
            break;
        }
        case MD_ENGAGE: {
            float close = b.kind == AK_KNIGHT || b.kind == AK_SHIELDBEARER ? .85f : 1.f;
            if (prey) {     // measured to the nearest part of him, not to where his feet were
                Vector3 v = flat(partPos(gs, *t, nearestPart(gs, *t, a.pos)) - a.pos); d = length(v); u = normalize(v, u); side = {-u.z, 0, u.x};
                if (b.lowGap > .2f && !swinging && now < b.pauseUntil) { keep(1.7f, .6f); want += side * (b.strafe * .4f); speed = .5f; break; }   // the blade barely reaches the floor: circle him in between
            }
            if (swinging) {
                // he walked into it: a good fighter does not wait for the drum roll to finish
                if (b.sw.phase == Swinger::WINDUP && b.skill > .5f && d < ideal + .1f && b.sw.t > std::max(.3f, b.sw.req.windup * .6f) && b.rng.chance(.35f * b.skill)) b.sw.req.windup = b.sw.t;
                // step into it, but let the target walk out if he is quick
                float aim = b.sw.req.kind == SW_THRUST ? b.range + .15f : b.sw.req.kind == SW_BASH ? .5f : ideal;
                if (b.sw.phase == Swinger::RECOVER && b.combo <= 0 && b.rng.chance(st.backstep)) want -= u * .7f;
                else keep(aim, .35f);
                speed = b.sw.phase == Swinger::WINDUP ? .8f : 1.f;
                // chain straight out of the follow-through
                if (b.sw.phase == Swinger::RECOVER && b.combo > 0 && d < ideal + .5f && !b.parry.holding(now)) {
                    SwingKind k = b.sw.req.kind; b.combo--;
                    beginSwing(S, w, b, a, *t, k, true);
                } else if (b.sw.phase == Swinger::RECOVER && b.sw.t < dt) {
                    float rest = (prey && b.lowGap > .2f ? 2.f : 1.f) * Lerp(1.5f, .3f, st.aggression) * (1.25f - .4f * b.skill) / (.6f + .4f * S.difficulty);
                    b.pauseUntil = now + (b.desperate ? .15f : b.rng.range(.6f, 1.2f) * rest);
                }
                break;
            }
            // Footwork: a good fighter lets the other blade pass in front of him and answers while it is still travelling
            const WeaponEntity* fw = nullptr; for (auto id : t->weapon) if (auto* e = gs.weapon(id); e && !fw && weaponDef(e->def).cls != WC_SHIELD) fw = e;
            float foeReach = .62f + (fw ? weaponDef(fw->def).length : .2f);
            bool foeSwings = fw && !isRanged(fw->def) && length(weaponPointVel(*fw, weaponDef(fw->def).length)) > 7;
            if (foeSwings && !b.foeSwing && d < foeReach + .35f && b.rng.chance(st.backstep * b.skill * 1.1f)) { b.evadeT = .32f; b.punish = true; }
            b.foeSwing = foeSwings;
            bool fallen = prey;
            if (fallen && b.modeT > .3f && now >= b.pauseUntil && !b.desperate && b.rng.chance(.08f)) b.pauseUntil = now + b.rng.range(.3f, .8f) * (1.3f - st.aggression);   // lets him get up, mostly
            if (b.evadeT > 0) {
                b.evadeT -= dt; want -= u * 1.f; want += side * (b.strafe * .4f);
                if (b.evadeT <= 0) b.pauseUntil = std::min(b.pauseUntil, now);
                break;
            }
            bool ready = now >= b.pauseUntil || b.stompT > 0;
            float hold = ready ? ideal : ideal + .55f;
            keep(hold, .5f);
            if (!ready) want += side * (b.strafe * (b.kind == AK_SWORDSMAN || b.kind == AK_BOSS_TWINBLADE ? .8f : .35f));
            speed = close;
            if (d > ideal + 2.5f && (st.rush || b.desperate || b.phase > 1)) { b.sprint = true; if (b.kind == AK_FANATIC) want += side * (sinf((float)now * 6 + a.id) * .5f); }
            float msp = as ? as->moveSpeed : 3, tele = .5f * st.windup * b.mass;
            bool inRange = d < ideal + .2f + (boots ? 0.f : std::min(.9f, msp * tele * .55f));
            if (inRange && ready) {
                bool wild = b.kind == AK_BRUTE || b.kind == AK_BOSS_BUTCHER || b.desperate;
                if (!wild && friendInWay(w, a, t->pos, d, .45f)) {
                    want = side * b.strafe + u * .1f; if (++b.blocked > 12) { b.strafe = -b.strafe; b.blocked = 0; }
                } else if (b.stompT <= 0 && mayStrike()) {
                    b.blocked = 0;
                    b.combo = b.rng.i(st.combo + (b.phase > 1)) ;
                    if (b.kind == AK_PEASANT && b.morale > .5f && b.rng.chance(.25f)) b.pauseUntil = now + b.rng.range(.3f, .9f);   // hesitates
                    else if (boots) {
                        b.stompT = .55f; b.lowSwings = 0; S.nextStrike[t->id] = now + .5; b.pauseUntil = now + b.rng.range(1.1f, 1.8f) / (.6f + .4f * S.difficulty);
                    }
                    else { b.lowSwings += prey; beginSwing(S, w, b, a, *t, b.sw.strikes ? b.sw.req.kind : SW_KIND_COUNT, false); }
                    if (b.punish && b.sw.active()) { b.sw.req.windup = std::max(.2f, b.sw.req.windup * .6f); b.sw.req.feint = false; b.punish = false; }
                }
            }
            break;
        }
        case MD_RING: {
            float R = std::max(2.7f, ideal + 1.5f) + st.ring + .25f * (a.id % 3);
            if (d > R + 4) { b.sprint = st.rush; keep(R, .6f); }
            else { keep(R, .8f); speed = .75f; }
            // spread out: slide away from neighbours on the ring
            float me = atan2f(a.pos.x - t->pos.x, a.pos.z - t->pos.z), push = 0;
            Vector3 cover{}; int friends = 0;
            for (auto& [id, o] : S.brains) {
                if (id == a.id || o.target != b.target) continue;
                const Actor* f = gs.actor(id); if (!f) continue;
                float da = wrapAngle(me - atan2f(f->pos.x - t->pos.x, f->pos.z - t->pos.z));
                float gap = b.kind == AK_SHIELDBEARER && o.kind == AK_SHIELDBEARER ? .32f : .75f;
                if (fabsf(da) < gap) push += (da >= 0 ? 1 : -1) * (gap - fabsf(da)) / gap;
                if (b.kind == AK_SHIELDBEARER && (o.kind == AK_ARCHER || o.mode == MD_FLEE || o.mode == MD_LIMP)) { cover += f->pos; friends++; }
            }
            // increasing angle = +dx,-dz tangent; `side` is the attacker's right = decreasing angle... both seen from the target
            Vector3 tang{cosf(me), 0, -sinf(me)};
            if (b.kind == AK_SHIELDBEARER && friends) {   // stand between the player and whoever needs it
                Vector3 c = cover / (float)friends, p = t->pos + normalize(flat(c - t->pos)) * std::min(R, length(flat(c - t->pos)) * .6f);
                want = flat(p - a.pos); if (length(want) > 1) want = normalize(want);
            }
            want += tang * std::clamp(push * 1.2f, -1.f, 1.f);
            if (b.kind != AK_SHIELDBEARER) want += side * (b.strafe * .3f);
            // Waiting is not harmless: probe when he comes close, threaten when he does not
            if (d < ideal + .35f && mayStrike() && b.rng.chance((.1f + .25f * st.aggression) * dt * 17)) { b.combo = 0; beginSwing(S, w, b, a, *t, SW_KIND_COUNT, false); }
            else if (!swinging && d < R + .8f && now > b.fakeUntil && b.kind != AK_SHIELDBEARER && b.rng.chance(.012f + .02f * st.feint)) {
                SwingReq r; r.kind = b.rng.chance(.5f) ? SW_DOWN_LEFT : SW_DOWN_RIGHT; r.windup = 5; b.sw.start(r);
                b.fakeUntil = now + b.rng.range(.35f, .6f);
            }
            break;
        }
        case MD_FLEE: case MD_LIMP: {
            for (auto& e : gs.actors) if (e.alive && e.team != a.team) { Vector3 v = flat(a.pos - e.pos); want += normalize(v) * (1 / std::max(1.f, length(v))); }
            want = normalize(want) - flat(a.pos) * (.6f / std::max(4.f, S.world.radius)) + side * (b.strafe * .3f);
            b.sprint = b.mode == MD_FLEE; speed = b.mode == MD_LIMP ? .5f : 1.f;
            break;
        }
        case MD_COWER: want = u * -.35f; speed = .35f; break;
        case MD_FETCH: {
            const WeaponEntity* f = gs.weapon(b.fetch);
            b.fetchT += dt;
            Vector3 v = f ? flat(f->x.pos - a.pos) : Vector3{};
            if (!f || f->holder || b.fetchT > 7) { b.fetch = 0; b.fetchAgain = now + 2; b.reachT = 0; break; }
            want = length(v) > .35f ? normalize(v) : v; b.sprint = length(v) > 2;
            if (length(v) < 1.1f) {
                b.reachT += dt; b.sprint = false; want = want * .4f;
                if (b.reachT > .55f) {   // B_INTERACT should have done it by now
                    uint32_t id = b.fetch; b.fetch = 0; b.reachT = 0;
                    w.equip(a.id, id, armWorks(a, 0) ? 0 : 1);
                }
            } else b.reachT = 0;
            break;
        }
        case MD_CRAWL:
            keep(ideal * .7f, .4f); speed = .55f;
            if (d < b.reach + .15f && mayStrike() && b.arms > 0) {   // at the ankles
                beginSwing(S, w, b, a, *t, SW_KIND_COUNT, false);
                b.sw.req.part = b.rng.chance(.5f) ? P_SHIN_L : P_SHIN_R; b.sw.req.kind = b.rng.chance(.5f) ? SW_RIGHT_LEFT : SW_LEFT_RIGHT;
                b.pauseUntil = now + b.rng.range(.8f, 1.6f);
            }
            break;
        case MD_SHOOT: {
            Vector3 eye = we->x.pos, chest = partPos(gs, *t, P_CHEST);
            b.los = !w.rayStatic(eye, chest) && !friendInWay(w, a, t->pos, d - .5f, .35f);
            float nearest = 1e9f; for (auto& e : gs.actors) if (e.team != a.team && standing(e)) nearest = std::min(nearest, length(flat(e.pos - a.pos)));
            if (nearest < 3.6f) { want -= u; b.sprint = nearest < 2.8f && b.drawT <= 0; want += side * (b.strafe * .5f); }
            else if (!b.los) want = side * b.strafe + u * .25f;
            else { keep(8.5f, 2.5f); want += side * (b.strafe * .45f); speed = b.drawT > 0 ? .3f : .7f; }
            if (nearest < 2.1f && b.modeT > 1 && !b.drewKnife && isRanged(we->def) && b.rng.chance(.12f)) {   // no more room: knife out
                uint16_t knife = 0; int tier = 99;
                for (auto& k : weaponDefs()) if (k.cls == WC_DAGGER && k.tier < tier) knife = k.id, tier = k.tier;
                if (!knife) for (auto& k : weaponDefs()) if (k.cls == WC_SWORD1H && k.tier < tier) knife = k.id, tier = k.tier;
                if (knife) {
                    int h = b.hand; b.drewKnife = true; b.drawT = 0;
                    w.drop(a.id, h); w.equip(a.id, w.spawnWeapon(knife, {we->x.pos, {0, 0, 0, 1}}), h);
                    w.emit({EV_PICKUP, M_STEEL, 0, a.id, 0, a.pos, {}, {}, 1});
                    b.hand = strikingHand(w.st, a);
                }
            }
            break;
        }
        default: break;
    }
    if (b.mode != MD_ENGAGE && b.mode != MD_RING && b.mode != MD_CRAWL && b.mode != MD_WANDER && swinging && !b.sw.committed()) b.sw.cancel();

    // ---- specials
    if (b.sp == SP_NONE && b.mode == MD_ENGAGE && !swinging && now > b.spReady && b.legs == 2) {
        bool clear = d < 10 && !w.rayStatic(a.pos + Vector3{0, .6f, 0}, t->pos + Vector3{0, .6f, 0});
        AiSpecial s = SP_NONE;
        switch (b.kind) {
            case AK_BRUTE: if (d > 4 && clear) s = SP_CHARGE; break;
            case AK_FANATIC: if (d > 2.4f && d < 4.2f && b.rng.chance(.3f)) s = SP_LEAP; break;
            case AK_BOSS_BUTCHER: if (d > 1.8f && d < 5 && clear) s = SP_SLAM; else if (d > 5.5f && clear) s = SP_CHARGE; break;
            case AK_BOSS_TWINBLADE:
                if (d < 2.6f && b.rng.chance(b.phase > 1 ? .5f : .2f)) s = SP_WHIRL; else if (d > 3 && d < 7 && clear) s = SP_DASH; break;
            case AK_BOSS_KING:
                if (b.phase >= 3 && d > 3.5f && clear && b.hand >= 0) s = SP_THROW;
                else if (b.phase >= 2 && d > 2.5f && d < 5 && clear) s = SP_LEAP; break;
            default: break;
        }
        if (s != SP_NONE && !S.world.nearHazard(a.pos + u * std::min(d, 2.f), .3f)) startSpecial(b, s, now);
    }

    // ---- keep off each other, then around the scenery
    if (b.mode != MD_IDLE) {
        for (auto& f : gs.actors) {
            if (f.id == a.id || !f.alive || (f.status & ST_KNOCKED)) continue;
            if (f.team != a.team && b.mode != MD_FLEE) continue;
            Vector3 v = flat(a.pos - f.pos); float l = length(v), R = 1.05f + .3f * (a.body.bulk - 1) + (b.kind == AK_BRUTE ? 0.f : .3f);
            if (l < R && l > .01f) want += v * ((R - l) / R / l * 1.5f);
        }
    }
    // Around the scenery instead of straight at it
    if (t && d > 1.6f && (b.mode == MD_ENGAGE || b.mode == MD_RING || b.mode == MD_SHOOT || b.mode == MD_CHEER || b.mode == MD_CRAWL)) {
        float ahead = dot(want, u);
        if (ahead > .15f) if (Vector3 v = S.nav.lead(t->id, a.pos, t->pos); dot(v, u) < .97f) want = want - u * ahead + v * std::max(ahead, .6f);
    }
    if (length(want) > 1) want = normalize(want);
    want = want * speed;
    // Something between us and a distant target that local steering cannot see past: commit to a way round
    if ((b.mode == MD_ENGAGE || b.mode == MD_RING || b.mode == MD_FETCH) && d > ideal + 2.8f && t) {
        if (d < b.bestD - .25f) { b.bestD = d; b.noGainT = 0; }
        else if ((b.noGainT += dt) > 2.5f && b.detourT <= 0 && b.sp == SP_NONE) {
            // keep to one side until it has clearly failed; pick the one nearer the arena's middle first
            if (b.waySide == 0) b.waySide = dot(side, flat(a.pos)) > 0 ? -1.f : 1.f;
            if (++b.wayFails > 3) { b.waySide = -b.waySide; b.wayFails = 0; }
            b.detour = normalize(side * b.waySide - u * .1f); b.detourT = .8f + .3f * b.wayFails; b.noGainT = .3f; b.bestD = 99;
        }
        if (d > b.bestD + 1.5f) b.bestD = d;
    } else { b.bestD = 99; b.noGainT = 0; b.waySide = 0; b.wayFails = 0; }
    if (b.detourT > 0) { b.detourT -= dt; want = b.detour; }
    b.dir = steer(S.world, &w, a.pos, want, b.dir, .3f * a.body.bulk);
    // Wants to move but does not: try another way round
    bool pushing = length(b.dir) > .35f && !b.low && !(a.status & (ST_KNOCKED | ST_STUN | ST_FROZEN));
    if (length(flat(a.pos - b.stuckPos)) > .3f || !pushing) { b.stuckPos = a.pos; b.stuckT = std::max(0.f, pushing ? 0.f : b.stuckT - dt); }
    else if ((b.stuckT += dt) > .8f && d > ideal + .6f) {
        b.detour = normalize(side * b.strafe - u * .3f); b.strafe = -b.strafe; b.detourT = .7f; b.stuckT = 0;
    }
}
