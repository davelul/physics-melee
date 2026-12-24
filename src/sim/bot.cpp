#include "sim/bot.h"
#include <array>

namespace {
Vector3 flat(Vector3 v) { v.y = 0; return v; }

void think(BotState& b, const GameState& st, const Actor& me, float dt) {
    double now = st.time;
    uint32_t key = st.run.arena * 7919u + st.run.seed;
    if (key != b.arenaKey) { b.arenaKey = key; b.arena = buildArena(st.run.arena, st.run.seed); b.world.setArena(b.arena.get()); }
    b.world.refresh(st);
    b.hand = strikingHand(st, me);
    const WeaponEntity* we = b.hand >= 0 ? st.weapon(me.weapon[b.hand]) : nullptr;
    const WeaponDef& wd = weaponDef(we ? we->def : (uint16_t)0);
    if (!b.sw.active()) { b.range = strikeRange(st, me, b.hand); }
    b.interact = false; b.sprint = false;
    if ((b.strafeT -= dt) <= 0) { b.strafeT = b.rng.range(.8f, 2.2f); if (b.rng.chance(.5f)) b.strafe = -b.strafe; }

    // Whoever is close and dangerous; stick with a choice while it makes sense
    const Actor* t = nullptr; float bs = 1e9f; int close = 0; Vector3 crowd{};
    for (auto& e : st.actors) {
        if (!e.alive || e.team == me.team) continue;
        Vector3 v = flat(e.pos - me.pos); float d = length(v);
        if (d < 3.2f) { close++; crowd += e.pos; }
        float s = d + (e.id == b.target ? -.9f : 0.f) + (dot(normalize(v), yawForward(b.yaw)) < 0 ? .7f : 0.f) + (legsWorking(e) < 2 ? 1.2f : 0.f)
            + (strikingHand(st, e) < 0 ? 1.f : 0.f) + (e.body.kind == AK_ARCHER ? -1.5f : 0.f);
        if (s < bs) bs = s, t = &e;
    }
    b.target = t ? t->id : 0;
    Vector3 want{}; float speed = 1;

    // Friends on the ground come first when there is room for it
    const Actor* fallen = nullptr;
    for (auto& f : st.actors) if (f.alive && f.team == me.team && f.id != me.id && (f.status & ST_DOWN) && (!fallen || length(f.pos - me.pos) < length(fallen->pos - me.pos))) fallen = &f;
    const float fl = fallen ? length(flat(fallen->pos - me.pos)) : 0;
    if (fallen && (!t || length(flat(t->pos - fallen->pos)) > 3.5f)) {
        want = normalize(flat(fallen->pos - me.pos)) * (fl > .7f ? 1.f : 0.f); b.sprint = fl > 3; b.interact = fl < 1.6f;
        b.sw.cancel();
        b.dir = steer(b.world, nullptr, me.pos, want, b.dir, .3f);
        return;
    }
    if (!we && (armWorks(me, 0) || armWorks(me, 1))) {   // empty hands: grab something
        const WeaponEntity* best = nullptr; float bd = 9;
        for (auto& e : st.weapons) if (!e.holder && e.durability > 0 && weaponDef(e.def).cls != WC_SHIELD) { float d = length(flat(e.x.pos - me.pos)); if (d < bd) bd = d, best = &e; }
        if (best) {
            want = bd > .4f ? normalize(flat(best->x.pos - me.pos)) : Vector3{}; b.sprint = bd > 2;
            b.interact = bd < 1.3f && fmod(now, .4) < .2;
            b.dir = steer(b.world, nullptr, me.pos, want, b.dir, .3f);
            return;
        }
    }
    if (!t) {
        const Pickup* best = nullptr; float bd = 1e9f;
        for (auto& p : st.pickups) { float d = length(flat(p.pos - me.pos)); if (d < bd) bd = d, best = &p; }
        if (best) { want = flat(best->pos - me.pos); b.interact = bd < 1.2f && fmod(now, .6) < .2; }
        else if (length(flat(me.pos)) > b.world.radius * .4f) want = Vector3Negate(flat(me.pos)) * .1f;
        if (length(want) > 1) want = normalize(want);
        b.dir = steer(b.world, nullptr, me.pos, want * .8f, b.dir, .3f);
        return;
    }

    Vector3 to = flat(t->pos - me.pos), u = normalize(to, yawForward(me.yaw)), side{-u.z, 0, u.x};
    float d = length(to);
    const bool low = lyingLow(st, *t, me.pos.y);
    if (low) { to = flat(partPos(st, *t, nearestPart(st, *t, me.pos)) - me.pos); d = length(to); u = normalize(to, u); side = {-u.z, 0, u.x}; }
    if (low && !b.sw.active()) if (uint32_t key = we ? we->id : 0; key != b.lowFor) { b.lowFor = key; b.lowRange = groundRange(st, me, b.hand, b.lowGap); }
    bool shooting = we && wd.projSpeed > 0 && (isRanged(we->def) || d > 4);
    float ideal = low ? b.lowRange : std::max(.55f, b.range + b.sw.rangeBias);
    auto keep = [&](float dist, float slack) { want += u * std::clamp((d - dist) / slack, -1.f, 1.f); };
    bool ready = now >= b.pauseUntil && !b.parry.holding(now);

    if (shooting) {
        if (d < 4) { want -= u; want += side * (b.strafe * .5f); b.sprint = d < 2.6f && b.drawT <= 0; }
        else { keep(9, 3); want += side * (b.strafe * .4f); speed = b.drawT > 0 ? .4f : .8f; }
    } else if (b.sw.active()) {
        if (b.sw.phase == Swinger::RECOVER && b.combo <= 0) want -= u * .8f; else keep(ideal, .3f);
        if (b.sw.phase == Swinger::RECOVER && b.combo > 0 && d < ideal + .5f) {
            SwingReq r = b.sw.req; b.combo--;
            r.kind = chained(r.kind, b.rng); r.part = chooseTargetPart(b.rng, st, *t, b.skill, std::array{.3f, .35f, .2f, .15f}.data());
            r.windup = .14f; r.feint = false; b.sw.start(r);
        }
    } else {
        bool mobbed = close >= 3;
        if (mobbed && (!ready || b.rng.chance(.3f))) {   // give ground instead of standing in the middle
            want += normalize(flat(me.pos - crowd / (float)close)) + side * (b.strafe * .4f) - flat(me.pos) * .05f;
        } else {
            keep(ready ? ideal : ideal + .8f, .4f);
            if (!ready) want += side * (b.strafe * .7f);
            b.sprint = d > ideal + 5;
        }
        // Let the other one swing first if he is about to, then answer
        bool hisTurn = t->blade.x * t->blade.x + t->blade.y * t->blade.y > .75f && d < 2.4f && b.rng.chance(.5f * b.skill);
        if (ready && !hisTurn && d < ideal + .55f) {
            SwingReq r;
            static const float parts[4] = {.32f, .3f, .22f, .16f};
            r.part = chooseTargetPart(b.rng, st, *t, b.skill, parts);
            if (low) r.part = nearestPart(st, *t, me.pos);
            r.kind = low ? SW_OVERHEAD : chooseSwing(b.rng, wd.cls, r.part, b.sw.strikes ? b.sw.req.kind : SW_KIND_COUNT);
            if (r.kind == SW_THRUST) r.part = P_CHEST;
            float m = swingMass(wd);
            r.windup = Lerp(.4f, .2f, b.skill) * m; r.strike = .12f + .04f * m; r.recover = .22f * m;
            float e = Lerp(.25f, .03f, b.skill); r.error = {b.rng.range(-e, e), b.rng.range(-e, e)};
            r.power = me.stamina > .45f && b.rng.chance(.35f);
            r.feint = b.rng.chance(.06f);
            b.combo = b.rng.i(close >= 2 ? 2 : 3);
            b.sw.start(r);
            b.pauseUntil = now + r.windup + b.rng.range(.6f, 1.1f);
        }
    }
    for (auto& f : st.actors) {   // friends need room to swing too
        if (f.id == me.id || !f.alive || f.team != me.team) continue;
        Vector3 v = flat(me.pos - f.pos); float l = length(v);
        if (l < 1.6f && l > .01f) want += v * ((1.6f - l) / l);
    }
    if (length(want) > 1) want = normalize(want);
    b.dir = steer(b.world, nullptr, me.pos, want * speed, b.dir, .3f);
}
}  // namespace

Intent botPlay(BotState& b, const GameState& st, uint16_t id, float dt) {
    Intent in;
    const Actor* me = st.actor(id);
    if (!me || !me->alive) { b.sw.cancel(); return in; }
    if (!b.started) { b.started = true; b.yaw = me->yaw; }
    in.yaw = b.yaw; in.blade = b.sw.blade;
    if (st.run.phase != RP_FIGHT && (b.readyT -= dt) <= 0) { in.buttons |= B_READY; if (b.readyT < -.1f) b.readyT = 1; }
    if (me->status & (ST_DOWN | ST_KNOCKED | ST_STUN | ST_FROZEN)) { b.sw.cancel(); b.yaw = me->yaw; b.drawT = 0; return in; }
    double now = st.time;
    if ((b.thinkT -= dt) <= 0) { b.thinkT = .05f; think(b, st, *me, .05f); }

    const Actor* t = st.actor(b.target);
    if (t && !t->alive) t = nullptr;
    float yaw = length(b.dir) > .1f ? atan2f(b.dir.x, b.dir.z) : b.yaw, d = 99;
    const WeaponEntity* we = b.hand >= 0 ? st.weapon(me->weapon[b.hand]) : nullptr;
    if (t) {
        d = length(flat(t->pos - me->pos));
        Vector3 aim = t->pos + (actorVel(st, *t) - actorVel(st, *me)) * .1f;
        yaw = atan2f(aim.x - me->pos.x, aim.z - me->pos.z);
        Vector3 look = partPos(st, *t, b.sw.active() ? b.sw.req.part : P_CHEST);
        float reach = std::max(.4f, d);
        if (b.sw.active() && lyingLow(st, *t, me->pos.y)) { reach = std::max(.2f, length(flat(look - me->pos))); if (reach > .25f) yaw = atan2f(look.x - me->pos.x, look.z - me->pos.z); }
        in.pitch = std::clamp(atan2f(look.y - (me->pos.y + 1.45f), reach), -1.3f, .8f);
        const WeaponDef& wd = weaponDef(we ? we->def : (uint16_t)0);
        if (we && wd.projSpeed > 0 && (isRanged(we->def) || d > 4) && !b.sprint) {
            float p; solveBallistic(we->x.pos, partPos(st, *t, P_CHEST), actorVel(st, *t), wd.projSpeed, 9.8f, yaw, p); in.pitch = p;
            if (b.drawT <= 0 && now > b.pauseUntil) b.drawT = dt, b.aimT = 0;
            if (b.drawT > 0) {
                b.drawT += dt; bool xbow = wd.cls == WC_CROSSBOW;
                in.buttons |= !xbow ? B_ATTACK : me->draw >= .93f ? B_BLOCK : 0;
                bool full = me->draw > .93f || (me->draw <= 0 && b.drawT > std::max(.4f, wd.drawTime * 1.3f));
                if (full && fabsf(wrapAngle(yaw - me->yaw)) < .05f) b.aimT += dt;
                if (b.aimT > .12f || b.drawT > wd.drawTime * 2 + 3) { in.buttons = xbow ? in.buttons | B_ATTACK : in.buttons & ~B_ATTACK; b.drawT = 0; b.pauseUntil = now + .25; }
            }
        } else b.drawT = 0;
    }
    float rate = b.sw.committed() ? 3.f : 9.f;
    b.yaw = wrapAngle(b.yaw + std::clamp(wrapAngle(yaw - b.yaw), -rate * dt, rate * dt));
    b.yaw = wrapAngle(me->yaw + std::clamp(wrapAngle(b.yaw - me->yaw), -1.f, 1.f));
    in.yaw = b.yaw;

    if (!b.sw.committed()) {
        Parrier::Odds o{b.skill * .8f, now > b.dodgeReady ? .5f * b.skill : 0.f, Lerp(.25f, .06f, b.skill)};
        auto ans = b.parry.update(st, *me, o, b.rng, dt);
        if (ans == Parrier::DODGE) { b.dodgeReady = now + 1.4; b.dodgeT = .12f; b.sw.cancel(); }
        if (ans == Parrier::PARRY && !(b.sw.phase == Swinger::WINDUP && b.sw.t > b.sw.req.windup * .7f)) { b.wasParrying = true; b.sw.cancel(); }
    }
    if (b.wasParrying && b.parry.holding(now)) {
        b.sw.blade = slewBlade(b.sw.blade, b.parry.pose, 10 * dt); in.blade = b.sw.blade; in.buttons |= B_BLOCK;
    } else {
        if (b.wasParrying) { b.wasParrying = false; b.pauseUntil = 0; }   // riposte
        Vector2 guard{.3f, .15f};
        if (t) guard = {std::clamp(-t->blade.x * .5f, -.6f, .6f), std::clamp(t->blade.y * .5f + .15f, -.4f, .7f)};
        b.sw.step(st, *me, t, guard, dt, in);
        if (shieldHand(st, *me) >= 0 && !b.sw.active() && d < 6) in.buttons |= B_BLOCK;
    }
    if (d < 1.f && now > b.kickReady && !b.sw.active()) { in.buttons |= B_KICK; b.kickReady = now + 1.5; }
    Vector3 mv = b.dir;
    if (b.dodgeT > 0) { b.dodgeT -= dt; in.buttons |= B_DODGE; mv = yawRight(me->yaw) * (b.strafe * .8f) - yawForward(me->yaw) * .6f; }
    in.move = {dot(mv, yawRight(me->yaw)), dot(mv, yawForward(me->yaw))};
    if (b.sprint) in.buttons |= B_SPRINT;
    if (b.interact) in.buttons |= B_INTERACT;
    return in;
}
