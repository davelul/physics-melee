// Blade against blade, shield, stone; flail balls; props and hazards; sounds of things hitting the ground.
#include <set>
#include "sim/world_impl.h"
using namespace JPH;

namespace {
constexpr float G = 11.0f;
Vector3 limit(Vector3 v, float m) { float l = length(v); return l > m ? v * (m / l) : v; }
// Closest points of two segments; returns parameters.
void closest(Vector3 p, Vector3 d, Vector3 q, Vector3 e, float& s, float& t) {
    Vector3 r = p - q; float a = dot(d, d), b = dot(d, e), c = dot(e, e), f = dot(d, r), g = dot(e, r), den = a * c - b * b;
    s = den > 1e-8f ? std::clamp((b * g - c * f) / den, 0.f, 1.f) : .5f;
    t = std::clamp((b * s + g) / std::max(c, 1e-8f), 0.f, 1.f);
    s = std::clamp((b * t - f) / std::max(a, 1e-8f), 0.f, 1.f);
}
struct PropPhys { bool dynamic, box; Vector3 half; float mass; };
PropPhys propPhys(uint16_t t) {
    switch (t) {
        case PROP_BARREL: case PROP_EXPLOSIVE: return {true, false, {.3f, .45f, .3f}, 32};
        case PROP_CAGE: return {true, true, {.45f, .6f, .45f}, 45};
        case PROP_STATUE_HEAD: return {true, false, {.3f, .3f, .3f}, 70};
        case PROP_BRAZIER: return {true, false, {.25f, .4f, .25f}, 28};
        default: return {false, true, {.4f, .4f, .4f}, 100};
    }
}
// Hazards move on rails: pose as a function of the resting transform and Prop::t (seconds).
Xform hazardPose(const Xform& h, uint16_t type, float t) {
    Xform x = h;
    if (type == PROP_SAW) x.rot = QuaternionMultiply(h.rot, QuaternionFromAxisAngle({0, 0, 1}, t * 11));
    if (type == PROP_PENDULUM) x.rot = QuaternionMultiply(h.rot, QuaternionFromAxisAngle({0, 0, 1}, 1.15f * sinf(t * 1.7f)));
    if (type == PROP_SPIKES) {                           // 3.2 s down, a short warning, then up
        float c = fmodf(t, 5.f), up = c < 3.2f ? 0 : c < 3.6f ? .14f : c < 3.7f ? .14f + (c - 3.6f) * 8.6f : c < 4.5f ? 1 : 1 - (c - 4.5f) * 2;
        x.pos.y += (saturate(up) - 1) * .55f * 1.f;
    }
    return x;
}
}  // namespace

// ------------------------------------------------------------------------------- Jolt contacts
void SimWorld::Impl::Listener::OnContactAdded(const Body& a, const Body& b, const ContactManifold& m, ContactSettings&) {
    const Body *p = &a, *q = &b; Vec3 n = m.mWorldSpaceNormal;
    if (p->GetObjectLayer() == Layer::STATIC) { std::swap(p, q); n = -n; }
    ObjectLayer lp = p->GetObjectLayer(), lq = q->GetObjectLayer();
    if (lq == Layer::BODY && lp == Layer::BODY) return;
    Vec3 at = m.GetWorldSpaceContactPointOn1(0);
    float sp = (p->GetPointVelocity(at) - q->GetPointVelocity(at)).Dot(n);
    if (sp < 1.3f) return;
    std::scoped_lock l(mx);
    if (hits.size() < 256) hits.push_back({(uint32_t)p->GetUserData(), lq == Layer::STATIC ? 0u : (uint32_t)q->GetUserData(), (uint8_t)lp, (uint8_t)lq, R(at), R(n), sp});
}
void SimWorld::Impl::drainContacts(float dt) {
    std::vector<Hit> h;
    { std::scoped_lock l(listener.mx); h.swap(listener.hits); }
    std::erase_if(thud, [&](auto& k) { return (k.second -= dt) <= 0; });
    // the solver runs in threads: sort for reproducible event order
    std::sort(h.begin(), h.end(), [](const Hit& a, const Hit& b) { return a.a != b.a ? a.a < b.a : a.b != b.b ? a.b < b.b : a.speed > b.speed; });
    for (auto& x : h) {
        if (thud.count(x.a)) continue;
        if (WeaponEntity* e = w.st.weapon(x.a)) {
            const WeaponDef& d = weaponDef(e->def); Weap& wp = wb[e->id];
            const float E = .5f * std::min(d.mass, 3.f) * x.speed * x.speed;
            if (x.lb == Layer::BODY || E < 1.5f) continue;
            w.emit({EV_CLASH, x.b ? M_WOOD : M_STONE, 0, e->id, x.b, x.pos, e->vel, x.n, E * (e->holder ? 1.f : .5f)});
            if (e->holder && E > 12) wp.stun = std::max(wp.stun, std::min(.16f, .03f + E * .0015f));
            thud[x.a] = .12f;
        } else if (Piece* p = w.st.piece(x.a)) {
            const Actor* a = w.st.actor(p->actor);
            const bool ragdoll = p->attached && a && (!a->alive || (a->status & ST_KNOCKED));
            if (x.speed < 2.2f || !ragdoll || p->part > P_HEAD || thud.count(0x80000000u | p->actor)) continue;
            w.emit({EV_BODYFALL, M_STONE, 0, p->actor, p->id, x.pos, p->vel, x.n, x.speed});
            thud[0x80000000u | p->actor] = .45f;
        } else if (props.count(x.a) && x.speed > 2) {
            w.emit({EV_CLASH, M_WOOD, 1, 0, x.a, x.pos, {}, x.n, 6 * x.speed}); thud[x.a] = .3f;
        }
    }
}

// ------------------------------------------------------------------------------- flails
void SimWorld::Impl::flails(float dt) {
    for (auto& e : w.st.weapons) {
        const WeaponDef& d = weaponDef(e.def);
        if (d.cls != WC_FLAIL) continue;
        Weap& wp = wb[e.id];
        const float chain = d.length * .45f, r = d.zones.empty() ? .06f : d.zones[0].radius;
        Vector3 tip0 = e.prevX.apply({0, d.length * .55f, 0}), tip1 = e.x.apply({0, d.length * .55f, 0});
        if (!wp.hasBall || length(wp.ball - tip1) > chain + 1.2f) { wp.ball = tip1 - Vector3{0, chain, 0}; wp.ballVel = e.vel; wp.hasBall = true; }
        const int N = 4; const float h = dt / N;
        Vector3 tv = (tip1 - tip0) / dt, pull{};
        if (const Actor* a = w.st.actor(e.holder)) if (const ActorSim& s = acts[a->id].s; s.aimed && s.mark && s.swing > .3f) {
            // a flick of the wrist at the right moment: a player's ball bends toward the one it is meant for
            const Vector3 to = a->pos + s.bladeAt - wp.ball; const float sp = length(wp.ballVel), l = length(to);
            if (sp > 2.5f && l < 1.1f && dot(to, tv) > 0) wp.ballVel = normalize(wp.ballVel / sp + to * (14 * dt / std::max(l, .2f)), wp.ballVel) * std::min(sp + 30 * dt, 15.f);
        }
        for (int k = 1; k <= N; k++) {
            Vector3 tip = lerp(tip0, tip1, (float)k / N), old = wp.ball;
            wp.ballVel.y -= G * h; wp.ballVel = wp.ballVel * (1 - .25f * h);
            wp.ball += wp.ballVel * h;
            Vector3 q = wp.ball - tip; float l = length(q);
            if (l > chain) {
                Vector3 n = q / l; float vr = dot(wp.ballVel - tv, n);
                wp.ball = tip + n * chain;
                if (vr > 0) { wp.ballVel -= n * vr; pull += n * vr; }
            }
            Vector3 hit, nn;
            if (length(wp.ball - old) > 1e-5f && w.rayStatic(old, wp.ball + normalize(wp.ball - old) * r, &hit, &nn)) {
                wp.ball = hit + nn * (r + .002f); float vn = dot(wp.ballVel, nn);
                if (vn < 0) {
                    if (vn < -2.5f && wp.clashCd <= 0) { w.emit({EV_CLASH, M_STONE, 0, e.id, 0, hit, wp.ballVel, nn, .5f * d.mass * .6f * vn * vn}); wp.clashCd = .15f; }
                    wp.ballVel -= nn * (vn * 1.3f); wp.ballVel = wp.ballVel * .97f;
                }
            }
        }
        // the hand feels the ball
        if (e.holder) bi().AddImpulse(wp.body, J(limit(pull * (d.mass * .35f), .9f)), J(tip1));
        e.flailHead = wp.ball;
    }
}

// ------------------------------------------------------------------------------- blade against blade and shield
// Rotating blades cross far more than their own thickness per tick, so this is solved with exact sweeps instead of contacts.
void SimWorld::Impl::clashes(float dt) {
    struct Body_ { WeaponEntity* e; const WeaponDef* d; Actor* a; ActorSim* s; Weap* w; bool shield; float reach; };
    std::vector<Body_> v;
    for (auto& e : w.st.weapons) {
        wb[e.id].clashCd -= dt;
        if (!e.holder) continue;
        Actor* a = w.st.actor(e.holder); if (!a) continue;
        const WeaponDef& d = weaponDef(e.def);
        v.push_back({&e, &d, a, &acts[a->id].s, &wb[e.id], d.cls == WC_SHIELD, bladeReach(d)});
    }
    auto pointVel = [&](const Body_& b, Vector3 p) { return b.e->vel + cross(b.e->angVel, p - b.e->x.apply(b.w->com)); };
    // response along n (pointing from A to B) at p. Masses include the arm behind the weapon; a guard is braced.
    auto inv = [&](const Body_& b, Vector3 p, Vector3 n) {
        const WeaponFeel f = weaponFeel(*b.d);
        float brace = 1 + 2.2f * b.s->guard, r = length(cross(p - b.e->x.pos, n));
        return (1 / f.massEff + r * r / f.inertia) / brace;
    };
    auto kickBack = [&](Body_& b, Vector3 p, Vector3 J_) {
        const WeaponFeel f = weaponFeel(*b.d); float brace = 1 + 2.2f * b.s->guard;
        Vector3 r = p - b.e->x.pos, dw = cross(r, J_) / (f.inertia * brace), dv = J_ / (f.massEff * brace);
        b.e->angVel += dw; b.e->vel += dv + cross(dw, b.e->x.dir(b.w->com));
        b.e->angVel = limit(b.e->angVel, 30);
        bi().SetLinearAndAngularVelocity(b.w->body, J(b.e->vel), J(b.e->angVel));
    };
    auto move = [&](Body_& b, Vector3 t) { b.e->x.pos += t; bi().SetPosition(b.w->body, J(b.e->x.pos), EActivation::Activate); };

    for (size_t i = 0; i < v.size(); i++) for (size_t j = i + 1; j < v.size(); j++) {
        Body_ *A = &v[i], *B = &v[j];
        if (A->a->team == B->a->team || A->a == B->a) continue;
        if (length(A->e->x.pos - B->e->x.pos) > A->d->length + B->d->length + .6f) continue;
        if (A->shield && B->shield) continue;
        if (B->shield) std::swap(A, B);
        if (A->shield) {
            // ---- B strikes shield A
            float hw = .3f, hh = .3f;
            if (A->d->zones.size() > 1) { hw = fabsf(A->d->zones[0].b.x); hh = fabsf(A->d->zones[1].b.y); }
            const bool round = fabsf(hw - hh) < .03f, ball = B->d->cls == WC_FLAIL;
            const float face = .05f;
            int n = ball ? 11 : 10; float bestSp = 0, bestDepth = 0; Vector3 at{}; Vector3 N = A->e->x.dir({0, 0, 1}); bool hit = false, byBall = false;
            for (int q = 0; q <= n; q++) {
                const bool isBall = q == 11;
                Vector3 lp{0, B->reach * (.12f + .88f * std::min(q, 10) / 10.f), 0};
                Vector3 now = isBall ? B->w->ball : B->e->x.apply(lp), was = isBall ? now - B->w->ballVel * dt : B->e->prevX.apply(lp);
                Vector3 l0 = A->e->prevX.inv(was), l1 = A->e->x.inv(now);
                float z0 = l0.z - face, z1 = l1.z - face;
                if (z0 < -.02f || z1 > (isBall ? .05f : .012f) || z1 < -.45f) continue;
                Vector3 c = lerp(l0, l1, z0 - z1 > 1e-5f ? saturate(z0 / (z0 - z1)) : 1.f);
                bool in = round ? c.x * c.x + c.y * c.y < hw * hw * 1.06f : fabsf(c.x) < hw * 1.03f && fabsf(c.y) < hh * 1.03f;
                if (!in) continue;
                Vector3 p = A->e->x.apply({c.x, c.y, face});
                float sp = -dot((isBall ? B->w->ballVel : pointVel(*B, now)) - pointVel(*A, p), N);
                float depth = -z1 + .015f;
                if (!hit || sp > bestSp) { bestSp = sp; at = p; hit = true; byBall = isBall; }
                bestDepth = std::max(bestDepth, depth);
            }
            if (!hit) continue;
            if (byBall) {
                B->w->ball += N * std::min(bestDepth, .3f); B->e->flailHead = B->w->ball;
                float vn = dot(B->w->ballVel, N); if (vn < 0) B->w->ballVel -= N * (vn * 1.4f);
            } else move(*B, N * std::min(bestDepth, .14f));
            if (bestSp <= 0) continue;
            float kb = byBall ? 1 / (B->d->mass * .6f) : inv(*B, at, N), ka = inv(*A, at, N) * .6f, meff = 1 / (ka + kb), Jn = 1.28f * bestSp * meff, E = .5f * meff * bestSp * bestSp;
            if (!byBall) kickBack(*B, at, N * Jn);
            kickBack(*A, at, N * -Jn);
            if (E > 2.5f && A->w->clashCd <= 0) {
                A->w->clashCd = .11f;
                const bool up = A->s->guard > .5f;
                w.emit({EV_BLOCK, A->d->mat, 0, A->e->id, B->e->id, at, pointVel(*B, at), N, E});
                B->w->stun = std::max(B->w->stun, std::min(.24f, .06f + E * .0022f));
                w.shove(A->a->id, Vector3{-N.x, 0, -N.z} * std::min(2.2f, Jn * (up ? .035f : .055f)));
                if (up) { A->a->stamina = std::max(0.f, A->a->stamina - E * .0011f); A->s->idle = 0; }
                float weak = saturate(1 - E * (up ? .0035f : .008f));
                for (PartId p : {P_UARM_L, P_LARM_L, P_HAND_L}) w.weaken(A->a->id, p, std::max(up ? .4f : .15f, weak));
                // a braced shield throws the attacker off
                if (up && E > 14) { B->s->swing = 0; w.weaken(B->a->id, P_LARM_R, .45f); w.weaken(B->a->id, P_HAND_R, .45f); }
            }
            continue;
        }
        // ---- two blades
        Vector3 lo{0, -.05f, 0}, a1{0, A->reach, 0}, b1{0, B->reach, 0};
        auto gap = [&](const Xform& xa, const Xform& xb, Vector3& pa, Vector3& pb, Vector3& n, bool& inside) {
            Vector3 p = xa.apply(lo), d = xa.apply(a1) - p, q = xb.apply(lo), e = xb.apply(b1) - q; float s, t;
            closest(p, d, q, e, s, t);
            pa = p + d * s; pb = q + e * t; n = normalize(cross(d, e), {0, 0, 1});
            inside = s > .03f && s < .985f && t > .03f && t < .985f && length(cross(normalize(d), normalize(e))) > .12f;
            return dot(pb - pa, n);
        };
        const uint64_t key = (uint64_t)A->e->id << 32 | B->e->id;
        Vector3 p0, q0, n0, p1, q1, n1; bool in0, in1;
        float h0 = gap(A->e->prevX, B->e->prevX, p0, q0, n0, in0), h1 = gap(A->e->x, B->e->x, p1, q1, n1, in1);
        if (dot(n0, n1) < 0) { n1 = Vector3Negate(n1); h1 = -h1; }
        auto it = crossings.find(key);
        // remembered side: normal is stored through the sign of (A's direction x B's direction)
        float sg0 = h0 >= 0 ? 1.f : -1.f;
        if (it != crossings.end() && it->second.tick + 2 >= w.st.tick && in0) sg0 = it->second.side * (dot(n0, cross(A->e->prevX.dir({0, 1, 0}), B->e->prevX.dir({0, 1, 0}))) >= 0 ? 1.f : -1.f);
        const float thick = .022f;
        float pen = thick - sg0 * h1;                     // > 0: touching or passed through
        if (!in1 || (!in0 && it == crossings.end() && sg0 * h1 > 0) || pen <= 0 || pen > .6f) { if (it != crossings.end() && (!in1 || pen < -.1f)) crossings.erase(it); continue; }
        crossings[key] = {sg0 * (dot(n1, cross(A->e->x.dir({0, 1, 0}), B->e->x.dir({0, 1, 0}))) >= 0 ? 1.f : -1.f), w.st.tick};
        const Vector3 N = n1 * sg0, at = (p1 + q1) * .5f;     // from A to B
        float rel = -dot(pointVel(*B, at) - pointVel(*A, at), N);
        float ka = inv(*A, at, N), kb = inv(*B, at, N), corr = std::min(pen, .11f) / (ka + kb);
        move(*A, N * (-corr * ka)); move(*B, N * (corr * kb));
        if (rel <= 0) continue;
        float meff = 1 / (ka + kb), E = .5f * meff * rel * rel, Jn = (1 + (rel > 4 ? .38f : .05f)) * rel * meff;
        kickBack(*A, at, N * -Jn); kickBack(*B, at, N * Jn);
        if (E > 2.5f && A->w->clashCd <= 0 && B->w->clashCd <= 0) {
            A->w->clashCd = B->w->clashCd = .1f;
            const bool ga = A->s->guard > .5f, gb = B->s->guard > .5f;
            w.emit({ga || gb ? EV_BLOCK : EV_CLASH, A->d->mat, 0, gb ? B->e->id : A->e->id, gb ? A->e->id : B->e->id, at, pointVel(*A, at), N, E});
            if (ga || gb) w.emit({EV_CLASH, A->d->mat, 0, A->e->id, B->e->id, at, pointVel(*A, at), N, E});
            float st = std::min(.2f, .04f + E * .002f);
            A->w->stun = std::max(A->w->stun, st * (ga ? .25f : 1.f)); B->w->stun = std::max(B->w->stun, st * (gb ? .25f : 1.f));
            if (ga != gb && E > 10) (ga ? B : A)->s->swing = 0;                // parried: the arm folds, an opening
            w.shove(A->a->id, Vector3{-N.x, 0, -N.z} * std::min(1.2f, Jn * .02f)); w.shove(B->a->id, Vector3{N.x, 0, N.z} * std::min(1.2f, Jn * .02f));
        }
    }
    if (w.st.tick % 240 == 0) std::erase_if(crossings, [&](auto& c) { return c.second.tick + 120 < w.st.tick; });
}

// ------------------------------------------------------------------------------- props
void SimWorld::Impl::clearProps() {
    for (auto& [id, b] : props) { bi().RemoveBody(b.body); bi().DestroyBody(b.body); }
    props.clear();
}
void SimWorld::Impl::loadProps() {
    clearProps();
    for (auto& p : w.st.props) {
        if (!p.id || w.st.piece(p.id) || w.st.weapon(p.id) || props.count(p.id)) p.id = nextId++;
        else nextId = std::max(nextId, p.id + 1);
        if (p.broken) continue;
        const PropPhys ph = propPhys(p.type);
        RefConst<Shape> sh;
        CpuMesh m = buildPropMesh((PropType)p.type);
        if (!m.empty()) {
            Array<Vec3> pts; for (auto& v : m.v) pts.push_back(J(v.p * p.scale));
            ConvexHullShapeSettings hs(pts, .02f); hs.mHullTolerance = .01f;
            if (auto r = hs.Create(); r.IsValid()) sh = r.Get();
        }
        if (!sh) sh = ph.box ? (Shape*)new BoxShape(J(ph.half * p.scale), .02f) : new CylinderShape(ph.half.y * p.scale, ph.half.x * p.scale, .02f);
        const Xform x = ph.dynamic ? p.x : hazardPose(p.x, p.type, p.t);
        BodyCreationSettings bs(sh, J(x.pos), J(x.rot), ph.dynamic ? EMotionType::Dynamic : EMotionType::Kinematic, Layer::PROP);
        bs.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia; bs.mMassPropertiesOverride.mMass = ph.mass * p.scale * p.scale * p.scale;
        bs.mFriction = .75f; bs.mRestitution = .1f; bs.mAngularDamping = .35f; bs.mLinearDamping = .1f; bs.mUserData = p.id;
        bs.mIsSensor = p.type == PROP_SPIKES || p.type == PROP_SAW || p.type == PROP_PENDULUM;    // steel goes through people; the damage code decides how
        props[p.id] = {bi().CreateAndAddBody(bs, ph.dynamic ? EActivation::DontActivate : EActivation::Activate), R(sh->GetCenterOfMass()), p.x, !ph.dynamic};
        p.x = p.prevX = x;
    }
}
void SimWorld::Impl::syncProps(float dt, bool before) {
    if (before) {
        for (auto& p : w.st.props) {
            auto it = props.find(p.id);
            if (it == props.end()) continue;
            if (p.broken) { bi().RemoveBody(it->second.body); bi().DestroyBody(it->second.body); props.erase(it); continue; }
            if (!it->second.kinematic) continue;
            p.t += dt;
            Xform x = hazardPose(it->second.home, p.type, p.t);
            bi().MoveKinematic(it->second.body, J(x.pos), J(x.rot), dt);
        }
        std::set<uint32_t> live; for (auto& p : w.st.props) live.insert(p.id);
        for (auto it = props.begin(); it != props.end();) {
            if (live.count(it->first)) { ++it; continue; }
            bi().RemoveBody(it->second.body); bi().DestroyBody(it->second.body); it = props.erase(it);
        }
        return;
    }
    for (auto& p : w.st.props) {
        auto it = props.find(p.id);
        if (it == props.end()) continue;
        p.prevX = p.x;
        p.x = {R(bi().GetPosition(it->second.body)), R(bi().GetRotation(it->second.body))};
    }
}
