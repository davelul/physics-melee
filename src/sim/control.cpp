// Turns intents into movement, feet, actions and muscle forces.
#include "sim/mark.h"
#include "sim/world_impl.h"
using namespace JPH;

namespace {
constexpr float G = 11.0f;
struct Solid final : ObjectLayerFilter { bool ShouldCollide(ObjectLayer l) const override { return l == Layer::STATIC || l == Layer::PROP; } } solid;
struct AimLayers final : ObjectLayerFilter { bool ShouldCollide(ObjectLayer l) const override { return l == Layer::STATIC || l == Layer::BODY || l == Layer::PROP; } } aimLayers;
struct NotGroup final : BodyFilter {
    uint32_t g; explicit NotGroup(uint32_t g) : g(g) {}
    bool ShouldCollideLocked(const Body& b) const override { return b.GetCollisionGroup().GetGroupID() != g; }
};
Vector3 towards(Vector3 a, Vector3 b, float d) { Vector3 e = b - a; float l = length(e); return l <= d ? b : a + e * (d / l); }
float towards(float a, float b, float d) { return a < b ? std::min(b, a + d) : std::max(b, a - d); }
float ease(float dt, float rate) { return 1 - expf(-dt * rate); }
Vector3 limit(Vector3 v, float m) { float l = length(v); return l > m ? v * (m / l) : v; }
Vector3 flat(Vector3 v) { return {v.x, 0, v.z}; }
Vector3 angVelTo(Quaternion from, Quaternion to, float gain) {
    Quaternion q = QuaternionMultiply(to, QuaternionInvert(from));
    if (q.w < 0) q = {-q.x, -q.y, -q.z, -q.w};
    Vector3 v{q.x, q.y, q.z}; float s = length(v);
    return s < 1e-5f ? Vector3{} : v * (2 * atan2f(s, q.w) * gain / s);
}
Vector3 lookDir(float yaw, float pitch) { return yawForward(yaw) * cosf(pitch) + Vector3{0, sinf(pitch), 0}; }
}  // namespace

bool SimWorld::Impl::aimRay(uint16_t self, Vector3 a, Vector3 b, Vector3* hit) {
    RRayCast ray(J(a), J(b - a)); RayCastResult r;
    if (!phys->GetNarrowPhaseQueryNoLock().CastRay(ray, r, {}, aimLayers, NotGroup(self))) return false;
    *hit = a + (b - a) * r.mFraction;
    return true;
}

void SimWorld::Impl::setCapsule(Actor& a, Act& c, bool isSolid, bool lying) {
    if (isSolid != c.solid) { if (isSolid) charCol.Add(c.ch); else charCol.Remove(c.ch); c.solid = isSolid; }
    if (lying == c.lying) return;
    if (c.ch->SetShape(lying ? c.flat : c.tall, lying ? FLT_MAX : .15f, {}, solid, {}, {}, *temp)) c.lying = lying;
    (void)a;
}

// ------------------------------------------------------------------------------- feet
// Feet are planted in the world and only move in steps, so nothing skates.
void SimWorld::Impl::stepFeet(Actor& a, Act& c, float dt) {
    ActorSim& s = c.s;
    const float k = a.body.height / 1.8f, bw = k * a.body.bulk;
    const Vector3 f = yawForward(a.yaw), r = yawRight(a.yaw), v = flat(s.vel);
    const float speed = length(v), moving = saturate(speed / 1.2f);
    auto ground = [&](Vector3 p) { Vector3 h; p.y = a.pos.y + .45f; return w.rayStatic(p, p - Vector3{0, .9f, 0}, &h) ? h.y : a.pos.y; };
    auto base = [&](int i) {
        float sg = i ? 1.f : -1.f, still = 1 - moving, wide = (.140f + .03f * s.guard) * bw * (1 - .35f * moving);
        return a.pos + r * (sg * wide) + f * ((i ? -.20f : .19f) * k * still);
    };
    auto footYaw = [&](int i) { return a.yaw - (i ? .62f : -.05f) * (1 - moving); };
    if (!s.feetInit) {
        for (int i = 0; i < 2; i++) { auto& o = s.foot[i]; o = {}; o.pos = o.from = o.to = base(i); o.pos.y = ground(o.pos); o.yaw = footYaw(i); }
        s.feetInit = true;
    }
    const bool one = s.hop > 0;
    const float stride = (.85f + .36f * speed) * k, T = one ? .46f : stride / std::max(speed, .35f), duty = one ? .42f : .62f - .27f * saturate((speed - 1) / 4.5f);
    const bool walk = speed > .35f && s.grounded;
    if (walk) s.gait += 2 * PI * dt / T;
    for (int i = 0; i < 2; i++) {
        auto& o = s.foot[i];
        if (!s.grounded) { o.swing = false; o.t = 1; o.lift = 0; o.pos = base(i); continue; }
        if (!o.swing) {
            bool go = false; float dur = .2f;
            if (walk) {
                float ph = s.gait / (2 * PI) + (i && !one ? .5f : 0); ph -= floorf(ph);
                go = ph >= duty && ph < duty + .5f * (1 - duty); dur = std::max(.09f, (1 - duty) * T * (1 - (ph - duty) / (1 - duty)));
            } else {
                auto err = [&](int j) { return length(flat(s.foot[j].pos - base(j))) / k + .22f * fabsf(wrapAngle(s.foot[j].yaw - footYaw(j))); };
                float e = err(i);
                go = !s.foot[1 - i].swing && e > .13f && e >= err(1 - i) * .999f;
                dur = std::clamp(.26f - .2f * e, .14f, .24f);
            }
            if (go) { o.swing = true; o.t = 0; o.dur = dur; o.from = o.pos; }
        }
        if (o.swing) {
            o.t = std::min(1.f, o.t + dt / o.dur);
            Vector3 to = base(i) + v * (o.dur * (1 - o.t) + (walk ? duty * T * .5f : .06f));
            to.y = o.t < .02f ? ground(to) : o.to.y;
            o.to = to;
            float e = o.t * o.t * (3 - 2 * o.t);
            o.pos = lerp(o.from, to, e);
            o.lift = sinf(PI * o.t) * ((walk ? .045f + .10f * saturate(speed / 6) : .035f) + (one ? .06f : 0)) * k;
            o.yaw = wrapAngle(o.yaw + wrapAngle(footYaw(i) - o.yaw) * ease(dt, 16));
            if (o.t >= 1) {
                o.swing = false; o.lift = 0; o.pos.y = ground(o.pos);
                if (s.legScore[i] > 0) w.emit({EV_FOOTSTEP, M_STONE, (int16_t)i, a.id, 0, o.pos, v, {}, std::max(speed, .5f)});
            }
        } else {                                        // dragged along only when the leg would be torn off (dodge, knockback)
            Vector3 e = flat(o.pos - base(i)); float l = length(e), m = .62f * k;
            if (l > m) { Vector3 n = base(i) + e * (m / l); o.pos.x = n.x; o.pos.z = n.z; }
        }
    }
}

// ------------------------------------------------------------------------------- movement
void SimWorld::Impl::control(float dt) {
    for (size_t i = 0; i < w.st.actors.size(); i++) { Actor& a = w.st.actors[i]; controlActor(a, acts[a.id], dt); }
}
void SimWorld::Impl::controlActor(Actor& a, Act& c, float dt) {
    ActorSim& s = c.s;
    s.time += dt; s.breath += dt * (1.7f + 2.6f * (1 - a.stamina)); 
    auto has = [&](PartId p) { return a.piece[p] && !a.partDisabled(p); };
    if (!a.alive) {
        c.deadT += dt;
        if (c.lastStand > 0 && s.knock <= 0) {          // the body has not understood yet
            c.lastStand -= dt;
            float q = c.lastStand;
            s.intent = {}; s.intent.yaw = a.yaw + dt * 5 * sinf(s.time * 3 + a.id);
            s.intent.move = {.5f * sinf(s.time * 4 + a.id), .4f + .3f * sinf(s.time * 2.3f)};
            s.intent.blade = {sinf(s.time * 5), -.6f};
            for (int p = 0; p < PART_COUNT; p++) s.strength[p] = std::min(s.strength[p], .25f + .6f * saturate(q));
            if (c.lastStand <= 0) { s.knock = 1e9f; for (int h = 0; h < 2; h++) w.drop(a.id, h); }
        } else { setCapsule(a, c, false, true); c.hasTarget = false; return; }
    }
    const Intent in = s.intent;
    const uint16_t pressed = in.buttons & ~s.prevButtons;
    s.prevButtons = in.buttons;

    // which legs still carry weight
    for (int i = 0; i < 2; i++) {
        PartId th = i ? P_THIGH_R : P_THIGH_L, sh = i ? P_SHIN_R : P_SHIN_L, ft = i ? P_FOOT_R : P_FOOT_L;
        s.legScore[i] = !has(th) || !has(sh) ? 0.f : !has(ft) ? .5f : .55f + .45f * std::min({1.f, s.strength[th] * 1.25f, s.strength[sh] * 1.25f});
    }
    const bool spine = has(P_PELVIS) && has(P_BELLY), down = a.status & ST_DOWN;
    const int lost = (s.legScore[0] <= 0) + (s.legScore[1] <= 0);
    if (lost != 1 || !spine || down) s.hop = 0;
    // some fight on for a few hops before they fall
    if (lost == 1 && !down && spine && s.hop == 0 && a.player < 0 && a.id % 3 == 0 && s.rise >= 1 && s.knock <= 0) s.hop = 2.5f;
    const bool mustCrawl = down || !spine || lost == 2 || (lost == 1 && s.hop <= 0);
    c.downT = down ? c.downT + dt : 0;

    if (s.knock > 0) {
        if (!c.wasDown) {
            for (int h = 0; h < 2; h++) if (auto* e = w.st.weapon(a.weapon[h])) {
                uint32_t hand = a.piece[h || weaponDef(e->def).cls == WC_BOW ? P_HAND_L : P_HAND_R];
                if (Piece* p = w.st.piece(hand); p && length(p->x.pos - e->x.pos) < .3f) gripWith(*e, hand); else w.drop(a.id, h);
            }
            c.wasDown = true; c.hasTarget = false; s.kickT = s.thrustT = s.dodge = 0; a.draw = 0; }
        s.knock -= dt; a.status |= ST_KNOCKED; s.rise = 0; s.feetInit = false; s.push = {}; c.hv = {}; s.grounded = true;
        setCapsule(a, c, false, true);
        if (Piece* p = w.st.piece(a.piece[P_PELVIS] ? a.piece[P_PELVIS] : a.piece[P_CHEST])) {   // the capsule follows the fallen body
            Vector3 g = p->x.pos, h;
            g.y = w.rayStatic(g + Vector3{0, .3f, 0}, g - Vector3{0, 2, 0}, &h) ? h.y : g.y - .2f;
            c.ch->SetPosition(J(g)); c.ch->SetLinearVelocity(Vec3::sZero());
            s.vel = p->vel; a.pos = g;
            if (s.knock <= 0) {                          // start from the way he actually lies
                Vector3 front = p->x.dir({0, 0, 1}), head = p->x.dir({0, 1, 0});
                s.prone = front.y < .25f;
                Vector3 to = flat(s.prone ? head : Vector3Negate(head));
                if (fabsf(head.y) > .8f) to = yawForward(a.yaw);
                a.yaw = atan2f(to.x, to.z);
                s.twistHip = s.twistChest = 0; s.lean = {}; s.crawl = mustCrawl ? 1.f : 0.f;
            }
        }
        return;
    }
    if (c.wasDown) {
        for (uint32_t id : a.weapon) if (auto* e = w.st.weapon(id)) releaseGrip(*e);
        c.wasDown = false; a.status &= ~ST_KNOCKED; a.poise = std::max(a.poise, .6f); }
    a.status &= ~ST_KNOCKED;

    // a leg or the back gives way
    if (mustCrawl && s.crawl < .5f && s.rise >= .6f) {
        w.knockdown(a.id, down ? .9f : .7f);
        if (s.knock > 0) return;
    }
    if (s.hop > 0) { s.hop -= dt; if (s.hop <= 0) s.hop = -1; }
    if (lost == 1 && s.crawl > .9f && a.player >= 0 && (pressed & B_JUMP) && a.stamina > .3f && !down) { s.hop = 5; s.rise = .05f; s.prone = true; a.stamina -= .2f; }
    s.crawl = towards(s.crawl, mustCrawl ? 1.f : 0.f, dt * (mustCrawl ? 6.f : 1.6f));
    if (!mustCrawl && s.crawl > 0 && s.rise >= 1) { s.rise = .02f; s.prone = true; s.crawl = 0; }   // healed or revived: get up
    const bool crawling = s.crawl > .5f;
    s.rise = std::min(1.f, s.rise + dt * (crawling ? 1.6f : .92f));
    const float up = saturate((s.rise - .7f) / .3f);   // how much of the normal control is back
    setCapsule(a, c, true, crawling || s.rise < .5f);

    // what the crosshair is on; it moves slowly under a cut that is already on its way
    s.aimed = in.buttons & B_AIMED;
    s.mark = 0;
    if (s.aimed) {
        const BladeMark m = bladeMark(w.st, a, in.yaw, in.pitch);
        Vector3 to = m.actor ? m.at - a.pos : cameraPivot({}, a.body.height, in.yaw) + lookDir(in.yaw, in.pitch) * 2.6f;
        s.mark = m.actor; s.markDist = m.dist;
        to.y = std::max(to.y, .12f);
        s.stabAt = m.actor ? m.core - a.pos : to;
        s.bladeAt += (to - s.bladeAt) * ease(dt, s.swing > .6f ? 9.f : 26.f);
    }
    {   // someone inside the head of a long weapon: the hands slide up the shaft
        const WeaponEntity* e = w.st.weapon(a.weapon[0] ? a.weapon[0] : a.weapon[1]);
        const WeaponDef& d = weaponDef(e ? e->def : 0);
        float to = 0; const float head = headStart(d), room = hypotf(hypotf(s.bladeAt.x, s.bladeAt.z), std::max(0.f, 1.15f - s.bladeAt.y));
        const bool thrust = s.thrustT > 0 && s.thrustT < .3f;
        if (s.mark && e && isMelee(d) && d.cls != WC_FLAIL && head > .3f && (thrust || s.swing > .25f || s.power > .1f))
            to = std::clamp((thrust ? d.length + .30f : head + .55f) - room, 0.f, std::max(0.f, head - .30f));
        s.choke += (to - s.choke) * ease(dt, to > s.choke ? 24.f : 5.f);
        if (s.choke < .004f && to == 0) s.choke = 0;
    }
    // in a swing the shoulders square up to the one it is meant for; the camera looks past them
    float face = in.yaw;
    if (s.mark && (s.swing > .25f || s.power > .1f || s.thrustT > 0)) face += std::clamp(wrapAngle(atan2f(s.bladeAt.x, s.bladeAt.z) - in.yaw), -.8f, .8f);
    a.yaw = wrapAngle(a.yaw + std::clamp(wrapAngle(face - a.yaw), -11 * dt, 11 * dt) * (crawling ? .22f : .15f + .85f * up));
    a.pitch = std::clamp(in.pitch, -1.3f, 1.3f);
    const Vector2 drawn{std::clamp(in.blade.x, -1.f, 1.f), std::clamp(in.blade.y, -1.f, 1.f)};
    if (!s.aimed || !(a.weapon[0] || a.weapon[1])) { s.path.clear(); s.pathLeft = 0; a.blade = drawn; }
    else {                                              // drive() moves on along the path as the weapon keeps up
        if (s.path.empty() || Vector2Distance(s.path.back(), drawn) > .004f) s.path.push_back(drawn);
        float left = 0;
        for (size_t k = s.path.size() - 1; k > 0; k--) if ((left += Vector2Distance(s.path[k], s.path[k - 1])) > 2.8f) { s.path.erase(s.path.begin(), s.path.begin() + k - 1); break; }
        s.pathLeft = std::min(left, 2.8f) * 1.6f;
        a.blade = s.path[0];
    }
    s.stumble = std::max(0.f, s.stumble - dt);

    // blade speed asked for decides how far the arm reaches
    s.bladeV += (Vector2Distance(drawn, s.prevBlade) / dt - s.bladeV) * ease(dt, 60);
    float want = saturate((s.bladeV - 1.6f) / 5);
    s.swing = want > s.swing ? s.swing + (want - s.swing) * ease(dt, 30) : std::max(want, s.swing - dt * 3.2f);
    if (crawling) s.swing *= .6f;
    actions(a, c, dt, up > .3f || crawling ? pressed : 0);
    s.prevBlade = drawn;

    // walking
    const float walk = s.aimed && s.crawl < .5f ? in.yaw : a.yaw;
    const Vector3 f = yawForward(walk), r = yawRight(walk);
    s.grounded = c.ch->GetGroundState() == CharacterVirtual::EGroundState::OnGround;
    Vector2 mv = in.move; if (float l = Vector2Length(mv); l > 1) mv = mv / l;
    bool sprint = (in.buttons & B_SPRINT) && mv.y > .3f && a.stamina > .02f && !crawling && s.guard < .3f && s.hop <= 0;
    float legs = std::min(s.legScore[0], s.legScore[1]) < 1 ? .45f + .55f * std::min(s.legScore[0], s.legScore[1]) : 1;
    if (s.hop > 0) legs = .42f;
    float sp = s.moveSpeed * (sprint ? 1.55f : 1.f) * (mv.y < 0 ? 1 + .3f * mv.y : 1.f) * (1 - .10f * fabsf(mv.x)) * (1 - .38f * s.guard) * (1 - .15f * s.power) * (1 - .55f * s.aimW) * legs;
    if (a.status & ST_STUN) sp *= .45f;
    sp *= 1 - .55f * saturate(s.stumble * 2.5f);
    Vector3 wish = (f * mv.y + r * mv.x) * (sp * up);
    if (crawling) {
        float pull = .55f + .45f * sinf(s.gait * 2 + .6f);
        float arms = .35f + .65f * (.5f * has(P_LARM_L) + .5f * has(P_LARM_R));
        wish = (f * std::max(mv.y, -.5f) + r * (mv.x * .5f)) * ((down ? .40f : lost == 1 ? 1.5f : 1.15f) * arms * pull * saturate(s.rise * 2));
    }
    if (sprint && length(wish) > 1) { a.stamina -= .085f * dt; s.idle = 0; }
    if (s.hop > 0 && length(wish) > .5f) { a.stamina -= .12f * dt; s.idle = 0; }
    // small step into the swing
    float leap = 0;
    const bool ableStep = !crawling && s.grounded && s.stumble <= 0 && up > .9f;
    if (s.aimed && s.mark && ableStep && (s.swing > .3f || s.power > .15f || (s.thrustT > 0 && s.thrustT < .25f)) && mv.y > -.3f) {
        // the feet bring a short weapon to where a long one would already be
        const WeaponEntity* e = w.st.weapon(a.weapon[0] ? a.weapon[0] : a.weapon[1]);
        const WeaponDef& d = weaponDef(e ? e->def : 0);
        const Vector3 to = normalize(flat(s.bladeAt), f);
        const float gap = isMelee(d) ? s.markDist + .10f - standingReach(a, d, s.bladeAt.y) : 0;
        Vector3 ahead = a.pos + to * .7f;
        if (gap > 0 && gap < lungeReach(d) && w.rayStatic(ahead + Vector3{0, .6f, 0}, ahead - Vector3{0, 1.1f, 0})) {
            leap = std::min(gap / .13f, 3.4f + 2.4f * lungeReach(d)) * legs;
            const float along = dot(wish, to);
            if (along < leap) wish += to * (leap - along);
        } else if (gap < -.15f) {                        // near enough: do not run into him
            const float along = dot(wish, to);
            if (along > 0) wish -= to * (along * .8f);
        }
    } else if (s.swing > .5f && ableStep && mv.y >= 0) wish += f * (.45f * s.swing * (.6f + s.power));
    float acc = s.grounded ? (crawling ? 8.f : leap > 0 ? 60.f : length(wish) > length(c.hv) ? 24.f : 30.f) : 5.f;
    if (s.dodge > 0) { s.dodge -= dt; acc = 0; if (s.dodge <= 0) c.hv = limit(c.hv, s.moveSpeed); }
    Vector3 old = c.hv;
    c.hv = towards(c.hv, wish, acc * dt);
    Vector3 accel = (c.hv - old) / dt;
    s.push = s.push * expf(-dt * (s.grounded ? 4.6f : 1.f));
    if (length(s.push) < .05f) s.push = {};

    Vector3 cur = R(c.ch->GetLinearVelocity());
    float vy = cur.y - G * dt;
    if (s.grounded) {
        vy = -.4f;
        if ((pressed & B_JUMP) && up > .9f && !crawling && a.stamina > .06f && s.hop <= 0) {
            vy = 4.0f * (.6f + .4f * legs); a.stamina -= .06f; s.idle = 0; s.grounded = false;
            w.emit({EV_JUMP, M_NONE, 0, a.id, 0, a.pos, {}, {}, 1});
        }
        if (s.dodge > .2f) vy = 1.1f;
    }
    float fall = cur.y; bool wasAir = !s.grounded;
    c.ch->SetLinearVelocity(J(Vector3{c.hv.x + s.push.x, vy, c.hv.z + s.push.z}));
    CharacterVirtual::ExtendedUpdateSettings us;
    us.mWalkStairsStepUp = Vec3(0, .32f, 0);
    if (vy > 0) us.mStickToFloorStepDown = Vec3::sZero();
    c.ch->ExtendedUpdate(dt, phys->GetGravity(), us, {}, solid, {}, {}, *temp);
    a.pos = R(c.ch->GetPosition());
    s.vel = R(c.ch->GetLinearVelocity());
    if (!s.grounded) s.vel.y = cur.y; else s.vel.y = 0;
    bool now = c.ch->GetGroundState() == CharacterVirtual::EGroundState::OnGround;
    if (wasAir && now && fall < -1.5f) {
        w.emit({EV_LAND, M_STONE, 0, a.id, 0, a.pos, {}, {}, -fall});
        s.land = std::min(.16f, -fall * .02f);
        s.feetInit = false;
        if (fall < -9) { s.stumble = .6f; if (fall < -13) w.knockdown(a.id, 1.5f); }
    }
    s.air = towards(s.air, now ? 0.f : 1.f, dt * (now ? 12 : 7));
    s.land = std::max(0.f, s.land - dt * .55f);

    // hips lead, shoulders follow, blade comes last
    bool armed = a.weapon[0] || a.weapon[1];
    float hx = a.blade.x;
    if (WeaponEntity* e = w.st.weapon(a.weapon[0]); e && isMelee(weaponDef(e->def))) {
        Vector3 q = e->x.dir({0, 1, 0});
        if (q.x * q.x + q.z * q.z > .12f) { float now = wrapAngle(a.yaw - atan2f(q.x, q.z)) / (104 * DEG2RAD); hx = std::clamp(hx, now - .65f, now + .65f); }
    }
    s.handLag += std::clamp(hx - a.blade.x - s.handLag, -dt * 30, dt * 30);
    float tw = -std::clamp(a.blade.x + s.handLag, -1.f, 1.f) * (armed ? .62f + .22f * s.power : .55f) * (1 - .65f * s.guard) * (1 - .5f * s.crawl);
    if (s.thrustT > .09f && s.thrustT < .4f) tw += a.weapon[0] ? .55f : -.55f;
    if (s.punchT[0] > .1f) tw += .5f; if (s.punchT[1] > .1f) tw -= .5f;
    if (WeaponEntity* e = w.st.weapon(a.weapon[0]); e && weaponDef(e->def).cls == WC_BOW) tw = -1.02f * s.aimW;
    else if (e && weaponDef(e->def).cls == WC_THROWN && a.draw > 0) tw = -.75f * a.draw;
    float hold = std::min(s.strength[P_CHEST], s.strength[P_BELLY]);
    s.twistHip += (tw * .5f - s.twistHip) * ease(dt, 17 * hold);
    s.twistChest += (tw - s.twistChest) * ease(dt, (11 + 5 * s.power) * hold);

    Vector3 lean = accel * .011f + flat(s.vel) * (.014f + .003f * length(flat(s.vel))) + s.push * .055f + f * ((s.aimed ? .13f : .05f) * s.swing);
    if (s.dodge > 0) lean += normalize(c.hv, f) * .28f;
    if (s.stumble > 0) lean += Vector3{sinf(s.time * 9 + a.id), 0, cosf(s.time * 7)} * (.12f * saturate(s.stumble * 2));
    s.lean += (limit(lean, .42f) - s.lean) * ease(dt, 9);

    if (!crawling && s.rise > .97f) stepFeet(a, c, dt);
    else {
        s.feetInit = false;
        if (crawling) { float v = length(flat(s.vel)); s.gait += v * dt * 2 * PI / (.75f * a.body.height / 1.8f); }
    }
    a.stamina = std::clamp(a.stamina, 0.f, 1.f);
    s.idle += dt;
    if (s.idle > .55f) a.stamina = std::min(1.f, a.stamina + (.30f * s.staminaMul) * dt * (s.guard > .5f ? .45f : 1.f));
    if (a.pos.y < -30) { a.alive = false; s.knock = 1e9f; }
}

// ------------------------------------------------------------------------------- actions
void SimWorld::Impl::actions(Actor& a, Act& c, float dt, uint16_t pressed) {
    ActorSim& s = c.s;
    const uint16_t held = s.intent.buttons;
    const bool crawling = s.crawl > .5f, down = a.status & ST_DOWN;
    const WeaponEntity* we = w.st.weapon(a.weapon[0] ? a.weapon[0] : a.weapon[1]);
    const WeaponDef& d = weaponDef(we ? we->def : 0);
    const bool ranged = we && isRanged(d), thrown = we && d.cls == WC_THROWN;
    s.power = towards(s.power, (held & B_ATTACK) && !ranged && !thrown && a.stamina > .02f ? 1.f : 0.f, dt * 9);
    s.guard = towards(s.guard, (held & B_BLOCK) && !ranged && s.thrustT <= 0 && !down ? 1.f : 0.f, dt * 8);
    s.dodgeCd -= dt; s.attackCd -= dt; s.thrustCd -= dt;

    // effort
    if (we && !ranged) {
        float tip = length(we->angVel);
        if (tip > 6) { a.stamina -= dt * (.035f + .16f * s.power) * (.7f + .15f * d.mass); s.idle = std::min(s.idle, .3f); }
    }
    aimAndShoot(a, c, dt, pressed);

    if (s.thrustT > 0) { s.thrustT += dt; if (s.thrustT > .55f) s.thrustT = 0; }
    if (!ranged && (held & B_THRUST) && s.thrustT <= 0 && s.thrustCd <= 0 && a.stamina > .05f && !down) {
        a.stamina -= .07f + .02f * d.mass; s.idle = 0;
        if (we) { s.thrustT = .001f; s.thrustCd = .72f; }
        else { s.punchHand ^= 1; s.punchT[s.punchHand] = .36f; c.punchHit[s.punchHand] = 0; s.thrustCd = .5f; }
        if (!crawling && s.grounded) c.hv += yawForward(a.yaw) * 1.9f;
    }
    for (int h = 0; h < 2; h++) s.punchT[h] = std::max(0.f, s.punchT[h] - dt);
    if (!we && (held & B_ATTACK) && s.attackCd <= 0 && a.stamina > .04f && !down && s.crawl < .5f) {
        PartId hp = s.punchHand ? P_HAND_R : P_HAND_L;   // alternate; s.punchHand is the hand index that struck last
        int next = a.partDisabled(hp) ? s.punchHand : s.punchHand ^ 1;
        if (!a.partDisabled(next ? P_HAND_L : P_HAND_R)) {
            s.punchHand = next; s.punchT[next] = .36f; c.punchHit[next] = 0; s.attackCd = .27f; a.stamina -= .035f; s.idle = 0;
        }
    }
    if (!a.weapon[0] || !a.weapon[1]) punchHits(a, c, dt);

    if ((pressed & B_DODGE) && s.dodgeCd <= 0 && a.stamina > .12f && !crawling && s.grounded && s.hop <= 0 && s.stumble < .3f && s.rise >= 1) {
        Vector2 mv = s.intent.move;
        Vector3 dir = Vector2Length(mv) > .2f ? normalize(yawForward(a.yaw) * mv.y + yawRight(a.yaw) * mv.x) : Vector3Negate(yawForward(a.yaw));
        float legs = std::min(s.legScore[0], s.legScore[1]);
        c.hv = dir * ((5.0f + s.moveSpeed * .75f) * (.4f + .6f * legs)); s.dodge = .26f; s.dodgeCd = .75f; a.stamina -= .14f; s.idle = 0;
        w.emit({EV_JUMP, M_NONE, 1, a.id, 0, a.pos, dir, {}, .5f});
    }
    if (s.kickT > 0) { s.kickT -= dt; if (s.kickT > .55f - .36f && s.kickT < .55f - .15f && !s.kickHit) kickHits(a, c); if (s.kickT <= 0) s.kickT = 0; }
    else if ((pressed & B_KICK) && !crawling && s.grounded && a.stamina > .08f && s.hop <= 0 && s.legScore[0] > .5f && s.legScore[1] > .5f && s.rise >= 1) {
        s.kickT = .55f; s.kickHit = false; a.stamina -= .10f; s.idle = 0;
    }
    if (pressed & B_INTERACT) interact(a);
    if (pressed & B_DROP) {
        int h = a.weapon[0] ? 0 : 1; uint32_t id = a.weapon[h];
        if (id) { w.drop(a.id, h); w.weaponImpulse(id, w.st.weapon(id)->x.pos, (yawForward(a.yaw) * 2.f + Vector3{0, 1, 0}) * d.mass); }
    }
}

void SimWorld::Impl::interact(Actor& a) {
    int hand = !a.partDisabled(P_HAND_R) ? 0 : !a.partDisabled(P_HAND_L) ? 1 : -1;
    if (hand < 0) return;
    float best = 1.75f * a.body.height / 1.8f; uint32_t id = 0, proj = 0;
    for (auto& e : w.st.weapons) {
        if (e.holder) continue;
        Vector3 c = e.x.apply({0, weaponDef(e.def).com, 0}) - (a.pos + yawForward(a.yaw) * .35f);
        float d2 = length(flat(c)) + .3f * std::max(0.f, fabsf(c.y) - 1.f);
        if (d2 < best) { best = d2; id = e.id; }
    }
    for (auto& p : w.st.projectiles) {                  // pull a thrown axe back out
        if (weaponDef(p.def).cls != WC_THROWN || (!p.stuckPiece && length(p.vel) > 1)) continue;
        float d2 = length(flat(p.x.pos - a.pos));
        if (d2 < best) { best = d2; proj = p.id; }
    }
    if (proj) {
        const Projectile* p = nullptr; for (auto& q : w.st.projectiles) if (q.id == proj) p = &q;
        uint16_t def = p->def; Xform x = p->x;
        std::erase_if(w.st.projectiles, [&](Projectile& q) { return q.id == proj; });
        if (a.player >= 0 && a.weapon[0] && w.st.weapon(a.weapon[0])->def == def) {
            w.st.run.players[a.player].arrows++;
            w.emit({EV_PICKUP, M_NONE, 0, a.id, proj, x.pos, {}, {}, 1}); return;
        }
        id = w.spawnWeapon(def, x);
    }
    if (!id) return;
    const WeaponDef& d = weaponDef(w.st.weapon(id)->def);
    if (d.cls == WC_SHIELD) { if (a.partDisabled(P_HAND_L)) return; hand = 1; }
    if (d.twoHanded && a.weapon[1 - hand]) w.drop(a.id, 1 - hand);
    if (d.cls == WC_SHIELD && a.weapon[0] && weaponDef(w.st.weapon(a.weapon[0])->def).twoHanded) w.drop(a.id, 0);
    if (a.weapon[hand]) w.drop(a.id, hand);
    w.equip(a.id, id, hand);
    w.emit({EV_PICKUP, d.mat, (int16_t)d.id, a.id, id, a.pos + Vector3{0, 1, 0}, {}, {}, 1});
}

void SimWorld::Impl::aimAndShoot(Actor& a, Act& c, float dt, uint16_t pressed) {
    ActorSim& s = c.s;
    const uint16_t held = s.intent.buttons;
    int hand = a.weapon[0] ? 0 : 1;
    WeaponEntity* e = w.st.weapon(a.weapon[hand]);
    const WeaponDef& d = weaponDef(e ? e->def : 0);
    const float k = a.body.height / 1.8f;
    const Vector3 look = lookDir(s.intent.yaw, a.pitch);
    const bool ranged = e && isRanged(d), thrown = e && d.cls == WC_THROWN;
    // what is under the crosshair
    Vector3 from = a.pos + Vector3{0, 1.40f * k, 0} + yawRight(a.yaw) * (hand || d.cls == WC_BOW ? -.12f : .15f);
    Vector3 aim = look;
    if (a.player >= 0 && (ranged || thrown || s.thrustT > 0 || (held & B_THRUST) || !e)) {
        Vector3 p0 = cameraPivot(a.pos, a.body.height, s.intent.yaw), hit = p0 + look * 60;
        aimRay(a.id, p0 + look * .2f, hit, &hit);
        float dist = length(hit - from);
        if (dist < 1.2f) hit = from + look * 1.2f;
        if (ranged || thrown) {                         // the arrow drops; a practised archer holds over
            float v = std::max(8.f, d.projSpeed * (.35f + .65f * a.draw)), t = std::min(dist / v, 1.2f);
            hit.y += .5f * 9.8f * t * t;
        }
        aim = normalize(hit - from, look);
        if (dot(aim, look) < .6f) aim = look;
        if (s.aimed && s.mark && !ranged && !thrown) aim = normalize(a.pos + s.stabAt - from, look);
    }
    s.aim = normalize(s.aim + (aim - s.aim) * ease(dt, 30), look);
    auto* slot = a.player >= 0 ? &w.st.run.players[a.player] : nullptr;
    const bool arms = !a.partDisabled(P_HAND_L) && !a.partDisabled(P_HAND_R);
    const bool ammo = !slot || slot->arrows > 0;

    if (ranged) {
        const bool xbow = d.cls == WC_CROSSBOW, able = arms && s.rise >= 1 && s.stumble < .4f;
        bool raise = able && ((held & (B_ATTACK | B_BLOCK)) || (xbow && s.attackCd > 0 && a.draw < .2f));
        s.aimW = towards(s.aimW, raise ? 1.f : 0.f, dt * (raise ? 5.f : 2.8f));
        float rate = dt / std::max(.1f, d.drawTime) * (.55f + .45f * saturate(a.stamina * 3)) * d.speed;
        float v = 0;
        if (xbow) {
            if (able && ammo && a.draw < 1 && !raise) a.draw = std::min(1.f, a.draw + rate);
            else if (able && ammo && a.draw < 1) a.draw = std::min(1.f, a.draw + rate * .6f);
            if ((held & B_ATTACK) && a.draw >= 1 && s.aimW > .95f && s.attackCd <= 0) { v = d.projSpeed; a.draw = 0; s.attackCd = .35f; }
        } else {
            if (able && ammo && (held & B_ATTACK) && s.attackCd <= 0) {
                if (a.draw == 0) w.emit({EV_BOW_DRAW, d.mat, 0, a.id, e->id, e->x.pos, {}, {}, d.drawTime});
                if (s.aimW > .5f) a.draw = std::min(1.f, a.draw + rate); else a.draw = std::max(a.draw, .001f);
                a.stamina -= .06f * dt * (a.draw >= 1 ? 1.6f : 1.f); s.idle = 0;
            } else if (a.draw > .18f && able && ammo) { v = d.projSpeed * (.35f + .65f * a.draw); a.draw = 0; s.attackCd = .18f; }
            else if (a.draw > 0) a.draw = std::max(0.f, a.draw - dt * 6);
            if (a.stamina <= 0 && a.draw > .55f) a.draw -= dt * 1.2f;       // arms shake and give in
        }
        if (v > 0) {
            Vector3 dir = s.aim;
            if (a.draw == 0 && s.stumble > 0) dir = normalize(dir + rng.unit() * .06f);
            w.spawnProjectile(d.id, a.id, from + dir * (.62f * k), dir * v);
            if (slot) slot->arrows--;
            w.emit({EV_BOW_RELEASE, d.mat, 0, a.id, e->id, e->x.pos, dir, {}, v});
            w.weaponImpulse(e->id, e->x.pos, dir * -(d.projMass * v * .8f));
        }
        return;
    }
    s.aimW = towards(s.aimW, 0, dt * 4);
    if (thrown && s.crawl < .5f) {
        if ((held & B_ATTACK) && s.attackCd <= 0 && s.rise >= 1) { a.draw = std::min(1.f, a.draw + dt / std::max(.1f, d.drawTime)); s.idle = 0; }
        else if (a.draw > .35f) {
            float v = d.projSpeed * (.45f + .55f * a.draw);
            Vector3 dir = s.aim, at = from + Vector3{0, .25f * k, 0} + dir * (.5f * k);
            a.draw = 0; s.attackCd = .45f; s.thrustT = .12f; a.stamina -= .08f;
            uint16_t def = d.id; uint32_t id = e->id;
            w.spawnProjectile(def, a.id, at, dir * v);
            w.emit({EV_SWING, d.mat, 0, id, 0, at, dir, {}, v});
            if (slot && slot->arrows > 0) slot->arrows--;           // another one from the belt
            else if (slot) w.removeWeapon(id);
        } else a.draw = std::max(0.f, a.draw - dt * 5);
    } else if (!thrown) a.draw = 0;
    (void)pressed;
}

// ------------------------------------------------------------------------------- kicks and fists
void SimWorld::Impl::kickHits(Actor& a, Act& c) {
    ActorSim& s = c.s;
    const float k = a.body.height / 1.8f, str = std::max(.7f, s.weaponForce);
    Vector3 dir = lookDir(a.yaw, std::clamp(a.pitch * .7f, -.45f, .35f));
    Vector3 hip = a.pos + Vector3{0, .92f * k, 0} + yawRight(a.yaw) * (.09f * k);
    float ext = saturate((.55f - s.kickT - .14f) / .1f) * .98f * k, bestT = 9; const Piece* hit = nullptr;
    for (auto& p : w.st.pieces) {
        if (p.actor == a.id) continue;
        const Actor* o = w.st.actor(p.actor);
        if (o && o->alive && o->team == a.team) continue;
        const Vector3 half = partInfo(o ? o->body : BodyDef{}, p.part).half;
        Vector3 q = p.x.inv(hip), z = p.x.invDir(dir);
        for (float t = .25f; t <= ext + .08f; t += .06f) {          // foot-sized probe against the part's ellipsoid
            Vector3 e = (q + z * t) / (half + Vector3{.09f, .09f, .09f});
            if (dot(e, e) < 1) { if (t < bestT) { bestT = t; hit = &p; } break; }
        }
    }
    uint32_t prop = 0;
    for (auto& [id, b] : props) if (!b.kinematic) {
        Vector3 e = R(bi().GetCenterOfMassPosition(b.body)) - hip; float t = dot(e, dir);
        if (t > .1f && t < ext + .45f && length(flat(e - dir * t)) < .45f && t - .3f < bestT) { bestT = t - .3f; hit = nullptr; prop = id; }
    }
    if (!hit && !prop) return;
    s.kickHit = true;
    Vector3 at = hip + dir * bestT;
    c.hv -= flat(dir) * 1.2f;
    if (prop) {
        float m = 1 / std::max(1e-4f, bi().GetMotionType(props[prop].body) == EMotionType::Dynamic ? BodyLockRead(phys->GetBodyLockInterfaceNoLock(), props[prop].body).GetBody().GetMotionProperties()->GetInverseMass() : 1.f);
        bi().AddImpulse(props[prop].body, J((dir + Vector3{0, .25f, 0}) * std::min(230.f * str, m * 6)), J(at));
        w.emit({EV_KICK, M_WOOD, 0, a.id, prop, at, dir, {}, 1}); return;
    }
    const uint32_t id = hit->id; const uint16_t victim = hit->actor; const bool loose = !hit->attached;
    w.impulse(id, at, dir * ((loose ? 25.f : 55.f) * str));
    Actor* o = w.st.actor(victim); ActorSim* os = w.actorSim(victim);
    if (o && os && o->alive && !loose) {
        float m = 0; for (int p = 0; p < PART_COUNT; p++) m += partInfo(o->body, (PartId)p).mass;
        bool shield = o->weapon[1] && weaponDef(w.st.weapon(o->weapon[1])->def).cls == WC_SHIELD && os->guard > .5f && dot(yawForward(o->yaw), dir) < -.3f;
        w.shove(victim, flat(dir) * (6.2f * str * powf(74 / m, .8f) * (shield ? .7f : 1.f)));
        os->lastHitBy = a.id;
        if (shield) { for (PartId p : {P_UARM_L, P_LARM_L, P_HAND_L}) w.weaken(victim, p, .15f); os->guard = 0; }
        if (os->hop > 0) w.knockdown(victim, 1.0f);
        os->stumble = std::max(os->stumble, .45f);
        if (!shield) { o->poise -= .28f * str * 74 / m; hurtBlunt(w, id, at, dir, 38 * str * str, .06f, a.id); }
    } else hurtBlunt(w, id, at, dir, 45 * str * str, .06f, a.id);
    w.emit({EV_KICK, M_NONE, 0, a.id, id, at, dir, {}, 1});
}
void SimWorld::Impl::punchHits(Actor& a, Act& c, float dt) {
    ActorSim& s = c.s;
    for (int h = 0; h < 2; h++) {
        c.punchHit[h] -= dt;
        if (a.weapon[h] || c.punchHit[h] > 0) continue;
        Piece* hp = w.st.piece(a.piece[h ? P_HAND_L : P_HAND_R]);
        bool jab = s.punchT[h] > .12f && s.punchT[h] < .30f;
        if (!hp || (!jab && s.swing < .5f)) continue;
        for (auto& p : w.st.pieces) {
            if (p.actor == a.id || !p.attached) continue;
            Actor* o = w.st.actor(p.actor);
            if (!o || o->team == a.team || length(p.x.pos - hp->x.pos) > .5f) continue;
            Vector3 rel = hp->vel - p.vel; float sp = length(rel);
            if (sp < 3.2f) continue;
            Vector3 half = partInfo(o->body, p.part).half + Vector3{.05f, .05f, .05f};
            Vector3 tip = hp->x.pos + rel * (.03f / sp), e = p.x.inv(tip) / half;
            if (dot(e, e) > 1) continue;
            Vector3 dir = rel / sp; uint32_t id = p.id; uint16_t victim = o->id;
            w.impulse(id, tip, dir * (2.6f * sp * s.weaponForce));
            w.shove(victim, flat(dir) * (.10f * sp));
            if (auto* os = w.actorSim(victim)) os->lastHitBy = a.id;
            float E = .5f * 1.6f * sp * sp * s.weaponForce;       // fist and forearm
            c.punchHit[h] = .3f;
            hurtBlunt(w, id, tip, dir, E * 1.4f, .04f, a.id);
            break;
        }
    }
}

// ------------------------------------------------------------------------------- muscles
float SimWorld::Impl::weaponStrength(const Actor& a, const ActorSim& s, int hand, const WeaponDef& d) const {
    auto arm = [&](bool left) {
        PartId ps[3] = {left ? P_UARM_L : P_UARM_R, left ? P_LARM_L : P_LARM_R, left ? P_HAND_L : P_HAND_R};
        float m = 1; for (PartId p : ps) m = a.partDisabled(p) || !a.piece[p] ? 0.f : std::min(m, s.strength[p]);
        return m;
    };
    float me = arm(hand), other = arm(!hand);
    float v = d.twoHanded ? me * .5f + .5f * std::min(me, other) : me;
    v *= (.55f + .45f * saturate(a.stamina * 5)) * (1 + .45f * s.power) * (1 + .25f * s.guard) * (.35f + .65f * s.rise);
    if (a.status & ST_DOWN) v *= .4f;
    return v * s.weaponForce;
}

void SimWorld::Impl::driveWeapon(Actor& a, Act& c, WeaponEntity& e, const Xform& tg, int hand, float dt) {
    ActorSim& s = c.s; Weap& wp = wb[e.id];
    const WeaponDef& d = weaponDef(e.def); const WeaponFeel ft = weaponFeel(d);
    const float raw = weaponStrength(a, s, hand, d);
    wp.stun = std::max(0.f, wp.stun - dt);
    const float str = raw * (wp.stun > 0 ? .22f : 1.f), arm = saturate(raw / std::max(.2f, s.weaponForce));
    Vector3 v = R(bi().GetLinearVelocity(wp.body)), o = R(bi().GetAngularVelocity(wp.body));
    const Vector3 rc = e.x.dir(wp.com);

    // a blade that got wedged behind something is pulled free
    Vector3 sh = a.pos + Vector3{0, (s.crawl > .5f ? .35f : 1.40f) * a.body.height / 1.8f, 0};
    wp.lost = length(e.x.pos - sh) > 1.25f * a.body.height / 1.8f || length(e.x.pos - tg.pos) > .8f ? wp.lost + dt : 0;
    if (wp.lost > .35f) {
        bi().SetPositionAndRotation(wp.body, J(tg.pos), J(tg.rot), EActivation::Activate);
        bi().SetLinearAndAngularVelocity(wp.body, J(s.vel), Vec3::sZero()); e.x = e.prevX = tg; wp.lost = 0; wp.hasBall = false; return;
    }
    if (ft.swung) {
        const Vector3 dir = e.x.dir({0, 1, 0}), goal = tg.dir({0, 1, 0});
        auto az = [&](Vector3 q) { return wrapAngle(a.yaw - atan2f(q.x, q.z)); };   // + = right, always travels past the front
        Vector3 next = goal; float extra = 0;
        float a0 = az(dir), a1 = az(goal), level = std::max(length(flat(dir)), .01f) * std::max(length(flat(goal)), .01f);
        if (fabsf(a1 - a0) > .7f && level > .2f) {       // aim a little ahead at a time: the straight way would arc over the head
            float e0 = asinf(std::clamp(dir.y, -1.f, 1.f)), e1 = asinf(std::clamp(goal.y, -1.f, 1.f)), step = .55f / fabsf(a1 - a0);
            float el = e0 + (e1 - e0) * std::min(1.f, step * 1.7f), am = a0 + (a1 - a0) * step;
            next = yawForward(a.yaw - am) * cosf(el) + Vector3{0, sinf(el), 0};
            extra = fabsf(a1 - am) * cosf(el);
        }
        Vector3 ax = cross(dir, next); float sn = length(ax), err = atan2f(sn, dot(dir, next));
        ax = sn > 1e-4f ? ax / sn : e.x.dir({0, 0, 1});
        const float alpha = ft.torque * str / ft.inertia, total = err + extra + (s.path.size() > 1 ? s.pathLeft : 0);
        // heavy heads are let go a little too late to stop on the spot: follow-through
        const float brake = 1.0f + .45f * saturate((ft.inertia - .4f) / 2.5f);
        float spin = std::min({ft.maxSpin, sqrtf(2 * alpha * brake * total), 24 * total});
        Vector3 des = ax * spin;
        // split along last tick's axis: a fast roll must not leak into the swing as the blade turns
        const Vector3 dir0 = e.prevX.dir({0, 1, 0});
        float roll = dot(o, dir0); Vector3 perp = o - dir0 * roll; perp -= dir * dot(perp, dir);
        perp = towards(perp, des, alpha * (length(des) < length(perp) ? 1.35f : 1.f) * dt);
        if (total > .45f && s.swing > .25f && wp.stun <= 0) s.swing = std::min(1.f, s.swing + dt * 2.6f);   // stay in the swing until the weapon has got there
        // roll: the edge leads
        const Vector3 X = e.x.dir({1, 0, 0});
        Vector3 travel = cross(perp, dir) * .7f + cross(des, dir) * .5f + (tg.pos - e.x.pos) * 3.f;
        travel -= dir * dot(travel, dir);
        bool moving = length(travel) > 2.6f;
        Vector3 edge = moving ? travel : tg.dir({1, 0, 0});
        if (!moving && !ft.singleEdge && dot(edge, X) < 0) edge = Vector3Negate(edge);
        if (moving && !ft.singleEdge && dot(edge, X) < 0) edge = Vector3Negate(edge);
        edge = normalize(edge - dir * dot(edge, dir), X);
        float re = atan2f(dot(cross(X, edge), dir), dot(X, edge));
        if (fabsf(re) > 2.6f && re * roll < 0) re = -re;         // keep rolling the way it already goes
        float rmax = moving ? (ft.singleEdge ? 22.f : 26.f) : 9.f;
        roll = towards(roll, std::clamp(re * 28, -rmax, rmax), 900 * std::min(1.f, str) * dt);
        o = perp + dir * roll;
    } else {
        float quick = 15 / (1 + .10f * d.mass) * std::min(1.4f, str + .1f);
        Vector3 des = limit(angVelTo(e.x.rot, tg.rot, 17), quick);
        o = towards(o, des, 170 / (.6f + .25f * d.mass) * str * dt);
    }
    const float acc = ft.force * str / ft.massEff;
    Vector3 er = tg.pos - e.x.pos; float el = length(er);
    Vector3 des = (el > 1e-5f ? er * (std::min({20 * el, sqrtf(2 * acc * el), 6.5f}) / el) : Vector3{}) + s.vel;
    // velocities at the grip are taken over the whole tick (chords, not tangents) so a fast blade does not creep outward
    auto turn = [&](Vector3 r, Vector3 w_, float t) { float l = length(w_); return l < 1e-4f ? r : Vector3RotateByAxisAngle(r, w_ / l, l * t); };
    Vector3 grip = v - (rc - turn(rc, R(bi().GetAngularVelocity(wp.body)), -dt)) / dt;
    grip = towards(grip, des, (acc + 12) * dt);
    grip.y -= (1 - arm) * G * dt;
    v = grip + (turn(rc, o, dt) - rc) / dt;
    bi().SetLinearAndAngularVelocity(wp.body, J(v), J(o));
}

void SimWorld::Impl::drive(float dt) {
    for (auto& a : w.st.actors) {
        Act& c = acts[a.id]; ActorSim& s = c.s;
        for (int p = 0; p < PART_COUNT; p++) {
            if (a.partDisabled((PartId)p) || !a.alive) s.strength[p] = a.alive ? 0 : s.strength[p];
            else s.strength[p] = std::min(1.f, s.strength[p] + s.recover * dt);
        }
        if (s.knock > 0 || (!a.alive && c.lastStand <= 0)) { c.hasTarget = false; continue; }
        PoseInput in{&a, &s, a.pos, s.vel, w.st.weapon(a.weapon[0]), w.st.weapon(a.weapon[1])};
        if (s.path.size() > 1) if (auto* e = w.st.weapon(a.weapon[0] ? a.weapon[0] : a.weapon[1])) {
            // the blade goes along the line that was drawn: the next stretch comes when the weapon is close to this one
            const Vector3 dir = e->x.dir({0, 1, 0});
            size_t k = 0; s.pathWait += dt;
            while (k + 1 < s.path.size() && k < 6) {
                a.blade = s.path[k];
                if (s.pathWait < .25f && dot(dir, weaponTarget(in, a.weapon[0] ? 0 : 1).dir({0, 1, 0})) < .80f) break;
                k++; if (s.pathWait >= .25f) break;
            }
            if (k) { s.path.erase(s.path.begin(), s.path.begin() + k); if (s.pathWait < .25f) s.pathWait = 0; }
            a.blade = s.path[0];
        } else s.pathWait = 0;
        for (int h = 0; h < 2; h++) if (auto* e = w.st.weapon(a.weapon[h])) driveWeapon(a, c, *e, weaponTarget(in, h), h, dt);

        Xform t[PART_COUNT];
        computePose(in, t);
        const float wake = saturate(s.rise * 5 + .15f), feeble = (a.status & ST_DOWN) ? .55f : 1.f;
        for (int p = 0; p < PART_COUNT; p++) {
            if (!a.piece[p]) continue;
            float str = s.strength[p] * wake * feeble;
            if (p >= P_THIGH_L && s.crawl > .5f && s.legScore[p >= P_THIGH_R] <= 0) str = 0;
            for (PartId q = partInfo((PartId)p).parent; q != P_NONE; q = partInfo(q).parent)   // a limp arm drags its hand along
                if (q >= P_UARM_L && (a.partDisabled(q) || !a.piece[q])) str = 0;
            if (str <= .01f) continue;
            PieceBody& b = pb[a.piece[p]]; Piece* pc = w.st.piece(a.piece[p]);
            Vector3 v = R(bi().GetLinearVelocity(b.body)), o = R(bi().GetAngularVelocity(b.body));
            Vector3 fv{}, fo{};                          // the target's own motion, so quick limbs do not trail
            Vector3 tc = t[p].apply(b.com);
            if (c.hasTarget) { fv = limit((tc - c.target[p].apply(b.com)) / dt, 16); fo = limit(angVelTo(c.target[p].rot, t[p].rot, 1 / dt), 30); }
            const float gain = 40;
            Vector3 tv = limit((tc - pc->x.apply(b.com)) * gain, 9) + fv, to = limit(angVelTo(pc->x.rot, t[p].rot, gain), 18) + fo;
            float mix = 1 - expf(-dt * (p >= P_UARM_L && p <= P_HAND_R ? 150 : 100) * str * str);
            v = lerp(v, tv, mix); v.y += G * dt * std::min(1.f, str * 1.5f);
            bi().SetLinearAndAngularVelocity(b.body, J(v), J(lerp(o, to, mix)));
        }
        std::copy(t, t + PART_COUNT, c.target); c.hasTarget = true;
    }
}
