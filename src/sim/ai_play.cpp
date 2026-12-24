// Fast part of the enemy AI: turns the current decision into one tick of Intent at 120 Hz.
#include "sim/ai_brain.h"
#include "sim/combat.h"

namespace {
constexpr float ARROW_G = 9.8f;   // first guess, archers correct the rest from their own misses

Vector2 guardPose(const Brain& b, const Actor& a, const Actor* t, double now) {
    float sway = sinf((float)now * 1.7f + a.id) * .06f;
    if (b.mode == MD_CHEER) return {.25f, .75f + .2f * sinf((float)now * 5 + a.id)};
    if (b.mode == MD_COWER) return {.0f + sway * 2, .65f};
    if (b.mode == MD_FLEE) return {.5f, -.2f};
    Vector2 g{.35f, .1f};
    switch (b.kind) {
        case AK_BRUTE: case AK_BOSS_BUTCHER: g = {.75f, .55f}; break;     // over the shoulder
        case AK_KNIGHT: g = {.25f, .45f}; break;
        case AK_FANATIC: g = {.5f, .5f * sinf((float)now * 9)}; break;
        case AK_PEASANT: g = {.15f + 3 * sway, .15f}; break;              // shaky
        case AK_BOSS_KING: g = {.45f, -.45f}; break;                      // drags the blade
        default: break;
    }
    // Good fighters mirror the opponent's blade so the first cut already meets steel
    if (t && b.skill * styleOf(b.kind).parry > .4f) {
        float k = .65f * b.skill;
        g = Vector2Lerp(g, {std::clamp(-t->blade.x * .7f, -.7f, .7f), std::clamp(t->blade.y * .6f + .15f, -.6f, .8f)}, k);
    }
    g.x += sway;
    return g;
}

void defend(AiState& S, SimWorld& w, Brain& b, const Actor& a, float dt) {
    const Style& st = styleOf(b.kind);
    double now = w.st.time;
    if (b.sw.committed() || b.sp != SP_NONE || (a.status & ST_BLIND)) return;
    Parrier::Odds o;
    o.parry = saturate(b.skill * st.parry * 1.15f + (b.shield >= 0 ? .35f : 0.f));
    if (b.hand < 0 && b.shield < 0) o.parry = 0;
    o.dodge = now > b.dodgeReady ? st.backstep * b.skill * .6f : 0.f;
    o.reaction = Lerp(.26f, .05f, b.skill) / (.6f + .4f * S.difficulty);
    auto ans = b.parry.update(w.st, a, o, b.rng, dt);
    if (ans == Parrier::DODGE) { b.dodgeReady = now + 1.6; b.dodgeT = .12f; b.sw.cancel(); }
    if (ans != Parrier::PARRY) return;
    // The aggressive ones finish what they started
    if (b.sw.phase == Swinger::WINDUP && b.sw.t > b.sw.req.windup * (b.kind == AK_KNIGHT ? .4f : .6f) && (st.aggression > .7f || b.kind == AK_KNIGHT)) return;
    b.sw.cancel();
    b.wasParrying = true;
}

void shoot(AiState& S, SimWorld& w, Brain& b, const Actor& a, const Actor& t, float dt, Intent& in, float& yaw) {
    GameState& gs = w.st;
    const WeaponEntity* e = gs.weapon(a.weapon[std::max(0, b.hand)]);
    if (!e) return;
    const WeaponDef& d = weaponDef(e->def);
    double now = gs.time;
    float speed = d.projSpeed > 0 ? d.projSpeed : 35;
    Vector3 p = partPos(gs, t, b.skill > .7f && (a.id & 1) ? P_HEAD : P_CHEST), v = actorVel(gs, t) * Lerp(.45f, 1.f, b.skill);
    float py, pp; solveBallistic(e->x.pos, p, v, speed, ARROW_G, py, pp);
    yaw = py + b.aimErr.x + b.aimBias.x; in.pitch = pp + b.aimErr.y + b.aimBias.y;
    // Follow the last arrow and learn from where it went
    if (!b.arrow && b.watchArrow) for (auto& q : gs.projectiles) if (q.owner == a.id && q.age < .1f && !q.stuckPiece) { b.arrow = q.id; b.arrowBest = 1e9f; b.watchArrow = false; }
    if (b.arrow) {
        const Projectile* q = gs.findIn(gs.projectiles, b.arrow);
        float l = q ? length(p - q->x.pos) : 0;
        if (q && !q->stuckPiece && l < b.arrowBest) { b.arrowBest = l; b.arrowErr = p - q->x.pos; }
        else {
            float dist = std::max(3.f, length(p - a.pos));
            if (b.arrowBest < 4) {
                b.aimBias.y = std::clamp(b.aimBias.y + .5f * (b.arrowErr.y / dist + b.aimErr.y), -.15f, .15f);
                b.aimBias.x = std::clamp(b.aimBias.x - .3f * dot(b.arrowErr, yawRight(yaw)) / dist, -.12f, .12f);
            }
            b.arrow = 0;
        }
    }
    bool steady = fabsf(wrapAngle(yaw - a.yaw)) < .06f;
    if (b.drawT <= 0) {
        float dist = length(flat(t.pos - a.pos));
        if (now > b.shotReady && b.los && dist > 2.4f && dist < 30) {
            float s = Lerp(.055f, .012f, b.skill);
            b.aimErr = {b.rng.range(-s, s), b.rng.range(-s, s) * .6f};
            b.drawT = dt; b.aimT = 0; b.holdFor = Lerp(.8f, .25f, b.skill) / S.difficulty * b.rng.range(.8f, 1.3f);
        }
    }
    if (b.drawT > 0) {
        b.drawT += dt;
        const bool xbow = d.cls == WC_CROSSBOW;      // spans by itself while lowered; the trigger is instant
        if (!xbow) in.buttons |= B_ATTACK; else if (a.draw >= .93f || b.drawT > d.drawTime * 1.3f) in.buttons |= B_BLOCK;
        bool full = a.draw > .93f || (a.draw <= 0 && b.drawT > std::max(.5f, d.drawTime * 1.3f));
        if (full && b.los && steady) b.aimT += dt;
        if ((full && b.aimT > b.holdFor) || b.drawT > std::max(1.f, d.drawTime) * 2 + 3) {   // loose
            in.buttons = xbow ? in.buttons | B_ATTACK : in.buttons & ~B_ATTACK; b.drawT = 0; b.watchArrow = true;
            b.shotReady = now + Lerp(1.7f, .7f, b.skill) / S.difficulty * b.rng.range(.8f, 1.3f);
        }
    }
}
}  // namespace

void aiPlay(AiState& S, SimWorld& w, Brain& b, Actor& a, float dt) {
    GameState& gs = w.st;
    double now = gs.time;
    Intent in;
    if (!b.yawInit) { b.yawCmd = a.yaw; b.yawInit = true; }
    in.yaw = b.yawCmd; in.blade = b.sw.blade;
    if (a.status & (ST_KNOCKED | ST_STUN | ST_FROZEN)) {
        b.sw.cancel(); b.sp = SP_NONE; b.drawT = 0; b.stompT = 0; b.yawCmd = a.yaw; b.combo = 0;
        b.pauseUntil = std::max(b.pauseUntil, now + .25);
        w.setIntent(a.id, in);
        return;
    }
    const Actor* t = gs.actor(b.target);
    if (t && !t->alive) t = nullptr;
    if (b.sp != SP_NONE && playSpecial(S, w, b, a, t, dt, in)) { b.yawCmd = a.yaw; w.setIntent(a.id, in); return; }

    Vector3 to = t ? flat(t->pos - a.pos) : Vector3{};
    float d = length(to);
    float yaw = a.yaw;
    if (t) {
        Vector3 rel = actorVel(gs, *t) - actorVel(gs, a);
        yaw = yawTo(a.pos, t->pos + flat(rel) * (b.sw.active() ? .15f : .05f) * b.skill);
        Vector3 look = partPos(gs, *t, b.sw.active() ? b.sw.req.part : P_CHEST);
        float reach = std::max(.4f, d);
        if (b.sw.active() && lyingLow(gs, *t, a.pos.y)) {      // the part on the floor counts, not where his feet were
            reach = std::max(.2f, length(flat(look - a.pos)));
            if (reach > .25f) yaw = yawTo(a.pos, look);
        }
        in.pitch = std::clamp(atan2f(look.y - (a.pos.y + 1.45f * a.body.height / 1.8f), reach), -1.3f, .9f);
    }
    if ((b.mode == MD_FLEE || b.mode == MD_LIMP || b.mode == MD_FETCH || b.mode == MD_WANDER) && length(b.dir) > .1f && !b.sw.active()) yaw = atan2f(b.dir.x, b.dir.z);
    if (b.mode == MD_SHOOT && t) {
        if (b.sprint) { yaw = atan2f(b.dir.x, b.dir.z); b.drawT = 0; }
        else shoot(S, w, b, a, *t, dt, in, yaw);
    } else b.drawT = 0;

    // Turning is slower than a player's, and nearly locked once the blade is on its way: sidestepping works.
    float rate = Lerp(4.5f, 8.f, b.skill);
    if (b.kind == AK_KNIGHT) rate *= .75f;
    if (b.kind == AK_BRUTE || b.kind == AK_BOSS_BUTCHER) rate *= .6f;
    if (b.sw.phase == Swinger::WINDUP) rate *= .75f;
    if (b.sw.committed()) rate = Lerp(.8f, 2.4f, b.skill);
    b.yawCmd = wrapAngle(b.yawCmd + std::clamp(wrapAngle(yaw - b.yawCmd), -rate * dt, rate * dt));
    b.yawCmd = wrapAngle(a.yaw + std::clamp(wrapAngle(b.yawCmd - a.yaw), -.7f, .7f));
    in.yaw = b.yawCmd;

    if (b.mode == MD_ENGAGE || b.mode == MD_RING || b.mode == MD_SHOOT) defend(S, w, b, a, dt);
    bool parrying = b.wasParrying && b.parry.holding(now);
    if (b.sw.req.windup >= 4 && b.sw.phase == Swinger::WINDUP && now > b.fakeUntil) { b.sw.cancel(); b.fakeUntil = now + b.rng.range(2, 5); }
    if (parrying) {
        b.sw.blade = slewBlade(b.sw.blade, b.parry.pose, Lerp(5, 11, b.skill) * dt);
        in.blade = b.sw.blade; in.buttons |= B_BLOCK;
    } else {
        if (b.wasParrying) {   // steel met steel: hit back before he recovers
            b.wasParrying = false;
            if (t && b.mode != MD_SHOOT && b.rng.chance(b.skill * .9f) && d < b.reach + .3f) {
                SwingReq r; r.part = chooseTargetPart(b.rng, gs, *t, b.skill, styleOf(b.kind).parts);
                r.kind = b.sw.blade.x > .15f ? SW_RIGHT_LEFT : b.sw.blade.x < -.15f ? SW_LEFT_RIGHT : SW_OVERHEAD;
                r.windup = std::max(.14f, .26f * b.mass); r.strike = .12f + .04f * b.mass; r.recover = .3f;
                b.combo = 0; b.pauseUntil = now + .5; b.sw.start(r);
            }
        }
        b.sw.step(gs, a, t, guardPose(b, a, t, now), dt, in);
    }

    // Shields stay up unless the weapon needs the opening
    if (b.shield >= 0 && !b.sw.committed() && b.mode != MD_FLEE && b.mode != MD_FETCH && d < 6) {
        bool careful = b.kind == AK_SHIELDBEARER || b.kind == AK_KNIGHT || b.skill > .5f || d < 3.2f;
        if (careful && !(b.sw.phase == Swinger::WINDUP && b.sw.t > b.sw.req.windup * .8f)) in.buttons |= B_BLOCK;
    }
    if (b.kind == AK_KNIGHT && b.shield < 0 && !b.sw.active() && d < 3.5f) in.buttons |= B_BLOCK;
    if (b.mode == MD_COWER) in.buttons |= B_BLOCK;

    // Feet and foreheads: when unarmed, when crowded, and to open a shield
    if (t && standing(*t) && d < .95f + .25f * a.body.height / 1.8f && now > b.kickReady && b.legs == 2 && !b.sw.committed() && b.mode != MD_FLEE && b.mode != MD_COWER) {
        bool cramped = b.range > 1.05f && d < b.range - .3f;      // a halberd needs room: make some
        float p = b.hand < 0 ? .06f : cramped ? .03f : shieldHand(gs, *t) >= 0 ? .015f : .006f;
        if (b.rng.chance(p * dt * 120)) { in.buttons |= B_KICK; b.kickReady = now + (b.hand < 0 ? 1.1 : cramped ? 2 : 3); if (b.sw.phase == Swinger::WINDUP) b.sw.cancel(); }
    }
    if (b.stompT > 0 && t) {      // the boot, for whoever lies too low for the blade
        const float before = b.stompT; b.stompT -= dt;
        in.buttons |= B_KICK; in.buttons &= ~(B_BLOCK | B_ATTACK);
        const Piece* p = gs.piece(t->piece[nearestPart(gs, *t, a.pos)]);
        if (before > .25f && b.stompT <= .25f && p && length(flat(p->x.pos - a.pos)) < .75f && lyingLow(gs, *t, a.pos.y)) {
            const uint32_t id = p->id; const Vector3 at = p->x.pos + Vector3{0, .1f, 0};
            const ActorSim* as = w.actorSim(a.id); const float str = as ? std::max(.7f, as->weaponForce) : 1.f;
            if (ActorSim* os = w.actorSim(t->id)) os->lastHitBy = a.id;
            w.impulse(id, at, {0, -40.f * str, 0});
            hurtBlunt(w, id, at, {0, -1, 0}, 45 * str * str, .06f, a.id);
            w.emit({EV_KICK, M_NONE, 0, a.id, id, at, {0, -1, 0}, {}, 1});
        }
    }
    if (b.mode == MD_FETCH && b.reachT > 0 && fmodf(b.reachT, .2f) < .1f) in.buttons |= B_INTERACT;

    Vector3 mv = b.dir;
    if (b.dodgeT > 0) {
        b.dodgeT -= dt;
        in.buttons |= B_DODGE;
        mv = steer(S.world, &w, a.pos, normalize(yawRight(a.yaw) * b.strafe - yawForward(a.yaw) * .7f), {}, .3f);
    }
    in.move = {dot(mv, yawRight(a.yaw)), dot(mv, yawForward(a.yaw))};
    if (b.sprint) in.buttons |= B_SPRINT;
    w.setIntent(a.id, in);
}

// ------------------------------------------------------------------------------- set pieces
void startSpecial(Brain& b, AiSpecial s, double now) { b.sp = s; b.spT = 0; b.spStage = 0; b.sw.cancel(); b.combo = 0; b.wasParrying = false; (void)now; }

bool playSpecial(AiState& S, SimWorld& w, Brain& b, Actor& a, const Actor* t, float dt, Intent& in) {
    GameState& gs = w.st;
    double now = gs.time;
    ActorSim* as = w.actorSim(a.id);
    float quick = (.6f + .4f * S.difficulty) * (b.phase > 1 ? 1.2f : 1.f);
    b.spT += dt;
    Vector3 to = t ? flat(t->pos - a.pos) : yawForward(a.yaw);
    float d = length(to), yaw = atan2f(to.x, to.z);
    auto turn = [&](float rate) { in.yaw = wrapAngle(a.yaw + std::clamp(wrapAngle(yaw - a.yaw), -rate * dt, rate * dt)); };
    auto go = [&](Vector3 v) { in.move = {dot(v, yawRight(a.yaw)), dot(v, yawForward(a.yaw))}; };
    auto pose = [&](Vector2 p, float rate) { in.blade = b.sw.blade = slewBlade(b.sw.blade, p, rate * dt); };
    auto next = [&] { b.spStage++; b.spT = 0; };
    auto end = [&](float rest, float cd) { b.sp = SP_NONE; b.spT = 0; b.pauseUntil = now + rest; b.spReady = now + cd * b.rng.range(.8f, 1.3f) / quick; };
    auto roar = [&](float m) { w.emit({EV_PAIN, M_NONE, 0, a.id, 0, partPos(gs, a, P_HEAD), {}, {}, m}); };
    if (!t) { end(.3f, 2); return false; }
    in.yaw = a.yaw;

    switch (b.sp) {
        case SP_CHARGE:   // lowers the head, runs in a straight line, and does not mind the scenery
            if (b.spStage == 0) {
                if (b.spT <= dt) roar(.7f);
                turn(4); pose({.9f, .8f}, 4); go(yawForward(a.yaw) * -.15f);
                if (b.spT > .75f / quick) { b.spDir = yawForward(a.yaw); next(); }
            } else if (b.spStage == 1) {
                float off = std::clamp(wrapAngle(yaw - atan2f(b.spDir.x, b.spDir.z)), -.8f * dt, .8f * dt);
                b.spDir = Vector3RotateByAxisAngle(b.spDir, {0, 1, 0}, off);
                in.yaw = atan2f(b.spDir.x, b.spDir.z); pose({1, .5f}, 5); go(yawForward(a.yaw)); in.buttons |= B_SPRINT;
                Vector3 chest = a.pos + Vector3{0, .8f, 0}, n;
                if (b.spT > .35f && w.rayStatic(chest, chest + b.spDir * (.45f * a.body.bulk + .35f), nullptr, &n) && dot(n, b.spDir) < -.6f) {
                    w.emit({EV_BODYFALL, M_STONE, 0, a.id, 0, a.pos, {}, {}, 2}); roar(.8f);
                    w.knockdown(a.id, 1.1f); end(1.2f, 7); break;                 // matador!
                }
                if (S.world.nearHazard(a.pos + b.spDir * .9f, .1f)) { end(.6f, 5); break; }
                if (dot(to, b.spDir) < b.reach * .9f) next();
                else if (b.spT > 2.2f) end(.8f, 6);
            } else {
                in.yaw = atan2f(b.spDir.x, b.spDir.z); go(yawForward(a.yaw) * (b.spT < .3f ? 1.f : .3f)); in.buttons |= B_ATTACK;
                pose({-1, -.1f}, 13); if (b.spT > .5f) end(1.f, 7);
            }
            break;

        case SP_SLAM: case SP_LEAP: {
            bool slam = b.sp == SP_SLAM;
            float tele = (slam ? .7f : b.kind == AK_FANATIC ? .28f : .55f) / quick;
            if (b.spStage == 0) {
                if (b.spT <= dt) roar(slam ? .9f : .4f);
                turn(6); pose({.1f, 1}, 6);
                if (b.spT > tele) { b.spDir = normalize(to); next(); }
            } else if (b.spStage == 1) {   // run-up and take-off
                go(b.spDir); in.buttons |= B_SPRINT; pose({.1f, 1}, 8); turn(3);
                float hop = (as ? as->moveSpeed : 3) * 1.6f * .75f;
                if (d < std::max(1.4f, hop) + (slam ? 0.f : b.reach * .5f) || b.spT > .7f) { in.buttons |= B_JUMP; next(); }
            } else if (b.spStage == 2) {
                go(b.spDir); in.buttons |= B_SPRINT; if (b.spT < .06f) in.buttons |= B_JUMP;
                bool falling = as && !as->grounded ? as->vel.y < .8f : b.spT > .25f;
                pose(falling ? Vector2{0, -1} : Vector2{.1f, 1}, falling ? 14.f : 8.f);
                if (falling) in.buttons |= B_ATTACK;
                if (b.spT > .15f && as && as->grounded) {
                    if (slam) {   // a hundred and eighty kilos of master butcher
                        w.emit({EV_LAND, M_STONE, 0, a.id, 0, a.pos, {}, {}, 4});
                        for (auto& f : gs.actors) {
                            if (f.id == a.id || !f.alive) continue;
                            Vector3 v = flat(f.pos - a.pos); float l = length(v);
                            if (l > .75f * a.body.bulk + .35f || (f.team == a.team && l > .9f)) continue;
                            w.knockdown(f.id, .8f);
                            if (f.piece[P_CHEST]) w.impulse(f.piece[P_CHEST], f.pos + Vector3{0, 1.2f, 0}, (normalize(v) + Vector3{0, .3f, 0}) * 70.f);
                        }
                    }
                    next();
                } else if (b.spT > 1.6f) next();
            } else {
                pose({0, -1}, 10); if (b.spT > (slam ? .5f : .2f)) end(slam ? 1.1f : .35f, slam ? 6.f : b.kind == AK_FANATIC ? 4.f : 5.f);
            }
            break;
        }
        case SP_WHIRL: {
            Vector2 low = aimBlade(gs, a, std::max(0, b.hand), partPos(gs, *t, P_BELLY), a.pos, yaw, 0, 0).blade;
            Vector2 out{1, std::clamp(low.y, -.7f, .4f)};
            if (b.spStage == 0) {
                if (b.spT <= dt) roar(.5f);
                turn(3); pose(out, 5);
                if (b.spT > .6f / quick) next();
            } else {
                in.yaw = wrapAngle(a.yaw + .5f);      // as fast as the body can turn, right hand leading
                pose(out, 4); in.buttons |= B_ATTACK;
                Vector3 v = steer(S.world, &w, a.pos, normalize(to) * (d > .9f ? .85f : .2f), {}, .3f); go(v);
                if (b.spT > (b.phase > 1 ? 2.f : 1.3f)) end(1.f, b.phase > 1 ? 4.f : 7.f);   // dizzy
            }
            break;
        }
        case SP_DASH:
            if (b.spStage == 0) { turn(8); pose({.95f, .1f}, 7); if (b.spT > .32f / quick) { b.spDir = normalize(to); next(); } }
            else if (b.spStage == 1) {
                go(b.spDir); turn(4); in.buttons |= B_SPRINT; if (b.spT < .1f) in.buttons |= B_DODGE; pose({1, .1f}, 6);
                if (d < b.reach * .95f || b.spT > .8f) next();
            } else {
                go(b.spDir * .7f); pose({-1, -.05f}, 13); in.buttons |= B_ATTACK;
                if (b.spT > .28f) { end(.2f, 4); b.combo = 2; SwingReq r; r.kind = SW_LEFT_RIGHT; r.windup = .15f; r.strike = .13f; b.sw.start(r); }
            }
            break;
        case SP_THROW:
            if (b.spStage == 0) {
                if (b.spT <= dt) roar(1);
                turn(5); pose({.5f, 1}, 5);
                if (b.spT > .85f / quick) next();
            } else {
                turn(1); pose({0, 0}, 14); in.buttons |= B_ATTACK;
                if (b.spT > .1f) {
                    uint32_t id = b.hand >= 0 ? a.weapon[b.hand] : 0;
                    if (const WeaponEntity* e = gs.weapon(id)) {
                        const WeaponDef& def = weaponDef(e->def);
                        float y, p; solveBallistic(e->x.pos, partPos(gs, *t, P_CHEST), actorVel(gs, *t) * .8f, 13, 11, y, p);
                        Vector3 v = yawForward(y) * (13 * cosf(p)) + Vector3{0, 13 * sinf(p), 0};
                        w.drop(a.id, b.hand); w.scaleWeaponVelocity(id, 0, 0);
                        e = gs.weapon(id);
                        w.weaponImpulse(id, e->x.apply({0, def.com + .06f, 0}), v * def.mass);
                        b.fetch = id; b.fetchT = 0;
                    }
                    end(.5f, 9);
                }
            }
            break;
        default: b.sp = SP_NONE; return false;
    }
    if (b.sp == SP_NONE) b.yawCmd = a.yaw;
    return true;
}
