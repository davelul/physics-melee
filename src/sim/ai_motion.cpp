#include "sim/ai_motion.h"
#include "sim/pose.h"

namespace {
Vector2 toward(Vector2 a, Vector2 b, float d) {
    Vector2 e = b - a; float l = Vector2Length(e);
    return l <= d ? b : a + e * (d / l);
}
Vector2 clampBox(Vector2 b) { return {std::clamp(b.x, -1.f, 1.f), std::clamp(b.y, -1.f, 1.f)}; }

// Fill in the pose state that a real strike would have built up (fields that this ActorSim happens to have).
template <class S> void primePose(S& s, uint16_t buttons, bool striking, bool crawling) {
    if constexpr (requires { s.swing; }) s.swing = striking && !(buttons & (B_BLOCK | B_THRUST)) ? 1.f : 0.f;
    if constexpr (requires { s.guard; }) s.guard = buttons & B_BLOCK ? 1.f : 0.f;
    if constexpr (requires { s.power; }) s.power = buttons & B_ATTACK ? 1.f : 0.f;
    if constexpr (requires { s.thrustT; }) s.thrustT = buttons & B_THRUST ? .24f : 0.f;
    if constexpr (requires { s.crawl; }) s.crawl = crawling ? 1.f : 0.f;
}
template <class S> void primeTwist(S& s, float x) {
    if constexpr (requires { s.twistChest; }) { s.twistChest = -x * .45f; s.twistHip = -x * .22f; }
}

// A throwaway copy of the actor that weaponTarget() can be asked hypothetical questions about.
struct Probe {
    Actor a; ActorSim s{}; const WeaponEntity *r, *l; int hand; float len, spot; Vector3 feet;
    Probe(const GameState& st, const Actor& me, int h, Vector3 feet, float yaw, float pitch, uint16_t buttons, bool striking = true)
        : a(me), r(st.weapon(me.weapon[0])), l(st.weapon(me.weapon[1])), hand(h), feet(feet) {
        a.yaw = yaw; a.pitch = pitch; a.pos = feet;
        for (auto& x : s.strength) x = 1;
        s.intent.yaw = yaw; s.intent.pitch = pitch; s.intent.buttons = buttons;
        const Piece* c = st.piece(me.piece[P_CHEST]);
        primePose(s, buttons, striking, c && c->x.pos.y - me.pos.y < .6f * me.body.height / 1.8f);
        const WeaponEntity* e = h ? l : r;
        const WeaponDef& d = weaponDef(e ? e->def : (uint16_t)0);
        len = std::max(.15f, d.length); spot = sweetSpot(d);
    }
    Xform at(Vector2 b) {
        a.blade = s.intent.blade = b; primeTwist(s, b.x);
        return weaponTarget({&a, &s, feet, {}, r, l}, hand);
    }
};
float segDist(Vector3 p, Vector3 a, Vector3 b, float& t) {
    Vector3 ab = b - a;
    t = saturate(dot(p - a, ab) / std::max(1e-6f, dot(ab, ab)));
    return length(p - (a + ab * t));
}
template <class Cost> Vector2 minimise(Cost cost) {
    Vector2 best{}; float bc = 1e9f;
    for (int y = -2; y <= 2; y++) for (int x = -2; x <= 2; x++) {
        Vector2 b{x * .5f, y * .5f}; float c = cost(b);
        if (c < bc) bc = c, best = b;
    }
    for (float s = .25f; s > .03f; s *= .5f) {
        Vector2 o = best;
        for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
            if (!x && !y) continue;
            Vector2 b = clampBox({o.x + x * s, o.y + y * s}); float c = cost(b);
            if (c < bc) bc = c, best = b;
        }
    }
    return best;
}
}  // namespace

BladeAim aimBlade(const GameState& st, const Actor& me, int hand, Vector3 point, Vector3 feet, float yaw, float pitch, uint16_t buttons) {
    Probe p(st, me, std::max(0, hand), feet, yaw, pitch, buttons);
    BladeAim out{};
    const float spot = buttons & B_THRUST ? 1.f : p.spot;
    out.blade = minimise([&](Vector2 b) {
        Xform x = p.at(b); float t;
        float d = segDist(point, x.pos, x.apply({0, p.len, 0}), t);
        return d + .14f * fabsf(t - spot);
    });
    Xform x = p.at(out.blade);
    out.miss = segDist(point, x.pos, x.apply({0, p.len, 0}), out.along);
    return out;
}
float weaponReach(const GameState& st, const Actor& me, int hand, bool thrust) {
    Probe p(st, me, std::max(0, hand), {0, 0, 0}, 0, 0, thrust ? B_THRUST : 0);
    if (!p.r && !p.l) return .78f * me.body.height / 1.8f;     // fists
    float r = 0;
    for (float y : {-.5f, -.2f, .1f}) r = std::max(r, p.at({0, y}).apply({0, p.len, 0}).z);
    return r;
}
float sweetSpot(const WeaponDef& d) {
    if (d.cls == WC_FLAIL) return .95f;
    float sum = 0, w = 0;
    for (auto& z : d.zones) {
        if (z.type == Z_POINT || z.b.y < .2f * d.length) continue;
        float lo = std::min(z.a.y, z.b.y), hi = std::max(z.a.y, z.b.y), k = z.type == Z_EDGE ? 1.f : .6f;
        sum += k * (lo + (hi - lo) * (hi - lo > .4f * d.length ? .72f : .5f)); w += k;
    }
    return w > 0 ? std::clamp(sum / w / std::max(.1f, d.length), .5f, .98f) : .85f;
}
float strikeRange(const GameState& st, const Actor& me, int hand) {
    const WeaponEntity* e = hand >= 0 ? st.weapon(me.weapon[hand]) : nullptr;
    const WeaponDef& d = weaponDef(e ? e->def : (uint16_t)0);
    if (!e) return .62f;
    if (d.cls == WC_SPEAR) return weaponReach(st, me, hand, true) - .12f;
    return weaponReach(st, me, hand, false) - (1 - sweetSpot(d)) * d.length + .03f;
}
float groundRange(const GameState& st, const Actor& me, int hand, float& clearance) {
    float miss[13], best = 9; int n = 0;
    for (float z = .2f; n < 13; z += .12f, n++) {
        miss[n] = aimBlade(st, me, hand, {0, .15f, z}, {0, 0, 0}, 0, -atan2f(1.3f, z), 0).miss;
        best = std::min(best, miss[n]);
    }
    clearance = best;
    while (n > 1 && miss[n - 1] > best + .03f) n--;       // as far off as still reaches
    return .2f + .12f * (n - 1);
}
bool lyingLow(const GameState& st, const Actor& a, float floorY) {
    if (a.status & ST_KNOCKED) return partPos(st, a, P_CHEST).y - floorY < .85f;
    return partPos(st, a, P_CHEST).y - floorY < .7f * a.body.height / 1.8f;
}
PartId nearestPart(const GameState& st, const Actor& t, Vector3 to) {
    PartId best = P_CHEST; float bd = 1e9f;
    for (int k = 0; k < PART_COUNT; k++) if (const Piece* p = st.piece(t.piece[k])) {
        float dx = p->x.pos.x - to.x, dz = p->x.pos.z - to.z, d = dx * dx + dz * dz;
        if (k >= P_UARM_L) d += .15f;                      // the trunk matters more
        if (d < bd) bd = d, best = (PartId)k;
    }
    return best;
}
Vector3 weaponTip(const WeaponEntity& w) { return w.x.apply({0, weaponDef(w.def).length, 0}); }
Vector3 weaponPointVel(const WeaponEntity& w, float along) {
    return w.vel + cross(w.angVel, w.x.dir({0, along - weaponDef(w.def).com, 0}));
}
Vector3 partPos(const GameState& st, const Actor& a, PartId p) {
    if (const Piece* q = st.piece(a.piece[p])) return p == P_HEAD ? q->x.apply({0, -.10f * a.body.height / 1.8f, 0}) : q->x.pos;
    for (PartId f : {P_CHEST, P_BELLY, P_PELVIS}) if (const Piece* q = st.piece(a.piece[f])) return q->x.pos;
    return a.pos + Vector3{0, 1, 0};
}
Vector3 actorVel(const GameState& st, const Actor& a) {
    Vector3 v{}; int n = 0;
    for (PartId p : {P_CHEST, P_BELLY, P_PELVIS}) if (const Piece* q = st.piece(a.piece[p])) v += q->vel, n++;
    if (n) v = v / (float)n;
    v.y = 0;
    return v;
}
bool isRanged(uint16_t def) { auto c = weaponDef(def).cls; return c == WC_BOW || c == WC_CROSSBOW; }
bool armWorks(const Actor& a, int h) {
    return h ? !a.partDisabled(P_UARM_L) && !a.partDisabled(P_LARM_L) && !a.partDisabled(P_HAND_L)
             : !a.partDisabled(P_UARM_R) && !a.partDisabled(P_LARM_R) && !a.partDisabled(P_HAND_R);
}
int legsWorking(const Actor& a) {
    return (!a.partDisabled(P_THIGH_L) && !a.partDisabled(P_SHIN_L)) + (!a.partDisabled(P_THIGH_R) && !a.partDisabled(P_SHIN_R));
}
int strikingHand(const GameState& st, const Actor& a, bool shieldToo) {
    for (int h = 0; h < 2; h++) {
        const WeaponEntity* e = st.weapon(a.weapon[h]);
        if (e && armWorks(a, h) && (shieldToo || weaponDef(e->def).cls != WC_SHIELD)) return h;
    }
    return -1;
}
int shieldHand(const GameState& st, const Actor& a) {
    for (int h = 0; h < 2; h++)
        if (const WeaponEntity* e = st.weapon(a.weapon[h]); e && armWorks(a, h) && weaponDef(e->def).cls == WC_SHIELD) return h;
    return -1;
}

bool incomingThreat(const GameState& st, const Actor& me, float horizon, Threat& out) {
    Vector3 lo = partPos(st, me, P_PELVIS), hi = partPos(st, me, P_HEAD);
    Vector3 mv = actorVel(st, me);
    bool found = false; out.time = horizon;
    for (auto& w : st.weapons) {
        if (!w.holder || w.holder == me.id) continue;
        const WeaponDef& d = weaponDef(w.def);
        if (d.cls == WC_SHIELD || isRanged(w.def)) continue;
        if (length(w.x.pos - hi) > d.length + 2.0f) continue;
        float sp = length(weaponPointVel(w, d.length));
        if (sp < 3.5f) continue;
        const Actor* h = st.actor(w.holder);
        if (!h || h->team == me.team || !h->alive) continue;
        Vector3 grip = w.x.pos, dir = w.x.dir({0, 1, 0}), gv = weaponPointVel(w, 0) - mv;
        float om = length(w.angVel); Vector3 ax = normalize(w.angVel);
        for (float t = .03f; t < out.time; t += .04f) {
            Vector3 g = grip + gv * t, dd = Vector3RotateByAxisAngle(dir, ax, om * t);
            // closest approach of blade segment to the torso line, sampled along the blade
            float bd = 9; Vector3 bp{};
            for (int k = 2; k <= 5; k++) {
                Vector3 p = g + dd * (d.length * k / 5); float u;
                float q = segDist(p, lo, hi, u);
                if (q < bd) bd = q, bp = p;
            }
            if (bd < .34f) {
                out = {w.id, w.holder, t, bp, dd, sp}; found = true;
                break;
            }
        }
    }
    return found;
}
Vector2 parryBlade(const GameState& st, const Actor& me, int hand, const Threat& t, float yaw, float pitch) {
    Probe p(st, me, std::max(0, hand), me.pos, yaw, pitch, B_BLOCK);
    const Actor* h = st.actor(t.holder);
    Vector3 away = h ? h->pos - me.pos : yawForward(yaw); away.y = 0;
    Vector3 at = t.point + normalize(away) * .28f;
    return minimise([&](Vector2 b) {
        Xform x = p.at(b); float u;
        float d = segDist(at, x.apply({0, p.len * .15f, 0}), x.apply({0, p.len * .85f, 0}), u);
        return d + .30f * fabsf(dot(x.dir({0, 1, 0}), t.dir));
    });
}

Vector2 slewBlade(Vector2 a, Vector2 b, float d) { return toward(a, b, d); }

Parrier::Answer Parrier::update(const GameState& st, const Actor& me, const Odds& o, Rng& r, float dt) {
    double now = st.time;
    Threat th;
    if (!incomingThreat(st, me, .38f, th)) return holding(now) ? PARRY : NONE;
    if (holder != th.holder || now - seen > .3) {
        roll = r.chance(o.parry); dodge = !roll && r.chance(o.dodge);
        reactAt = now + o.reaction * r.range(.7f, 1.2f); holder = th.holder; noticed++; parries += roll;
    }
    seen = now;
    if (now < reactAt) return NONE;
    if (dodge) { dodge = false; until = 0; return DODGE; }
    int h = strikingHand(st, me); if (h < 0) h = shieldHand(st, me);
    if (!roll || h < 0) return NONE;
    if ((solveT -= dt) <= 0) { pose = parryBlade(st, me, h, th, me.yaw, me.pitch); solveT = .04f; }
    until = now + .16;
    return PARRY;
}

SwingKind mirrored(SwingKind k) {
    switch (k) {
        case SW_RIGHT_LEFT: return SW_LEFT_RIGHT; case SW_LEFT_RIGHT: return SW_RIGHT_LEFT;
        case SW_DOWN_LEFT: return SW_DOWN_RIGHT; case SW_DOWN_RIGHT: return SW_DOWN_LEFT;
        case SW_RISE_LEFT: return SW_RISE_RIGHT; case SW_RISE_RIGHT: return SW_RISE_LEFT;
        case SW_OVERHEAD: return SW_RIGHT_LEFT; default: return SW_OVERHEAD;
    }
}
SwingKind chained(SwingKind k, Rng& r) {
    int i = r.i(3);
    switch (k) {   // the blade is now on the far side: come back from there
        case SW_RIGHT_LEFT: { SwingKind o[] = {SW_LEFT_RIGHT, SW_DOWN_RIGHT, SW_RISE_RIGHT}; return o[i]; }
        case SW_LEFT_RIGHT: { SwingKind o[] = {SW_RIGHT_LEFT, SW_DOWN_LEFT, SW_RISE_LEFT}; return o[i]; }
        case SW_DOWN_LEFT: { SwingKind o[] = {SW_LEFT_RIGHT, SW_RISE_RIGHT, SW_RISE_RIGHT}; return o[i]; }
        case SW_DOWN_RIGHT: { SwingKind o[] = {SW_RIGHT_LEFT, SW_RISE_LEFT, SW_THRUST}; return o[i]; }
        case SW_RISE_LEFT: { SwingKind o[] = {SW_DOWN_RIGHT, SW_LEFT_RIGHT, SW_OVERHEAD}; return o[i]; }
        case SW_RISE_RIGHT: { SwingKind o[] = {SW_DOWN_LEFT, SW_RIGHT_LEFT, SW_OVERHEAD}; return o[i]; }
        case SW_OVERHEAD: { SwingKind o[] = {SW_THRUST, SW_RISE_RIGHT, SW_RISE_LEFT}; return o[i]; }
        default: { SwingKind o[] = {SW_RIGHT_LEFT, SW_DOWN_LEFT, SW_DOWN_RIGHT}; return o[i]; }
    }
}
float swingMass(const WeaponDef& d) { return std::clamp(.72f + .22f * d.mass * std::max(.5f, d.length), .75f, 2.f); }

SwingKind chooseSwing(Rng& r, WeaponClass cls, PartId part, SwingKind last) {
    //                 R>L  L>R  DnL  DnR  Over RiL  RiR  Thr
    float w[8] = {1, .9f, 1, .8f, .7f, .4f, .4f, .4f};
    auto mul = [&](std::initializer_list<float> m) { int k = 0; for (float x : m) w[k++] *= x; };
    switch (cls) {
        case WC_SPEAR: mul({.3f, .3f, .2f, .2f, .3f, .2f, .2f, 9}); break;
        case WC_DAGGER: mul({1, 1, 1, 1, .6f, .8f, .8f, 3}); break;
        case WC_AXE1H: case WC_AXE2H: mul({1, .8f, 1.6f, 1.2f, 1.8f, .4f, .4f, 0}); break;
        case WC_MACE1H: case WC_HAMMER2H: mul({1.1f, .9f, 1.5f, 1.2f, 2.f, .5f, .5f, 0}); break;
        case WC_FLAIL: mul({1.5f, 1.2f, 1.3f, 1, 1, .3f, .3f, 0}); break;
        case WC_SCYTHE: mul({2, 2, .8f, .8f, .3f, .6f, .6f, 0}); break;
        case WC_POLEARM: mul({1, 1, 1, .8f, 1.6f, .5f, .5f, 1.6f}); break;
        case WC_FIST: mul({1, 1, 1, 1, .4f, 1, 1, 1.5f}); break;
        default: break;
    }
    if (part == P_HEAD) mul({1.3f, 1.3f, 1.2f, 1.2f, 1.3f, .3f, .3f, .4f});
    else if (part >= P_THIGH_L) mul({1.6f, 1.6f, .8f, .8f, .15f, .3f, .3f, .3f});
    else if (part >= P_UARM_L) mul({.7f, .7f, 1.4f, 1.4f, 1.3f, 1.1f, 1.1f, .3f});
    if (last < 8) w[last] *= .3f;
    float sum = 0; for (float x : w) sum += x;
    float p = r.f() * sum;
    for (int k = 0; k < 8; k++) if ((p -= w[k]) <= 0) return (SwingKind)k;
    return SW_RIGHT_LEFT;
}
PartId chooseTargetPart(Rng& r, const GameState& st, const Actor& t, float skill, const float weight[4]) {
    static const uint8_t group[PART_COUNT] = {1, 1, 1, 0, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3};
    static const float share[PART_COUNT] = {.15f, .4f, .45f, 1, .25f, .15f, .05f, .3f, .2f, .05f, .3f, .2f, 0, .3f, .2f, 0};
    float w[PART_COUNT], sum = 0;
    for (int k = 0; k < PART_COUNT; k++) {
        const Piece* p = st.piece(t.piece[k]);
        w[k] = p ? share[k] * weight[group[k]] : 0;
        if (p && p->armor) {   // good fighters go for the gaps
            const ArmorDef& d = armorDef(p->armor);
            float tough = saturate(p->armorHp * d.thickness * 250) * (matIsMetal(d.mat) ? 1.f : .5f);
            w[k] *= 1 - .85f * skill * tough;
        }
        sum += w[k];
    }
    float x = r.f() * sum;
    for (int k = 0; k < PART_COUNT; k++) if (w[k] > 0 && (x -= w[k]) <= 0) return (PartId)k;
    return P_CHEST;
}

bool solveBallistic(Vector3 from, Vector3 target, Vector3 tv, float speed, float g, float& yaw, float& pitch) {
    Vector3 p = target; float t = 0;
    for (int k = 0; k < 4; k++) {
        t = length(p - from) / std::max(1.f, speed);
        p = target + tv * t;
    }
    float dx = p.x - from.x, dz = p.z - from.z, h = p.y - from.y, d = sqrtf(dx * dx + dz * dz);
    yaw = atan2f(dx, dz);
    float v2 = speed * speed, disc = v2 * v2 - g * (g * d * d + 2 * h * v2);
    if (d < .01f) { pitch = 0; return true; }
    if (disc < 0) { pitch = PI / 4; return false; }
    pitch = atan2f(v2 - sqrtf(disc), g * d);
    return true;
}

// ------------------------------------------------------------------------------- playback
void Swinger::start(const SwingReq& r) {
    req = r; t = 0; solveT = 0; best = gap = 9; via = false; fresh = true; phase = WINDUP;
}
void Swinger::solve(const GameState& st, const Actor& me, const Actor* target, float lead, const Intent& in) {
    int hand = std::max(0, strikingHand(st, me));
    Vector3 p = me.pos + yawForward(in.yaw) + Vector3{0, 1.2f, 0};
    float yaw = in.yaw;
    if (target) {
        p = partPos(st, *target, req.part) + (actorVel(st, *target) - actorVel(st, me)) * lead;
        Vector3 d = p - me.pos;
        yaw = in.yaw + std::clamp(wrapAngle(atan2f(d.x, d.z) - in.yaw), -.5f, .5f);
    }
    uint16_t b = (req.kind == SW_THRUST ? B_THRUST : 0) | (req.power ? B_ATTACK : 0);
    Vector2 T = aimBlade(st, me, hand, p, me.pos, yaw, in.pitch, b).blade + req.error;
    Vector2 d{};
    switch (req.kind) {
        case SW_RIGHT_LEFT: d = {-1, -.08f}; break;  case SW_LEFT_RIGHT: d = {1, -.08f}; break;
        case SW_DOWN_LEFT: d = {-.75f, -.75f}; break; case SW_DOWN_RIGHT: d = {.75f, -.75f}; break;
        case SW_RISE_LEFT: d = {-.85f, .5f}; break;  case SW_RISE_RIGHT: d = {.85f, .5f}; break;
        case SW_OVERHEAD: d = {0, -1}; break;        default: break;
    }
    if (req.kind == SW_THRUST) {
        through = to = clampBox(T + bias); from = clampBox({T.x * .5f + .25f, T.y - .15f}); return;
    }
    if (req.kind == SW_BASH) { from = {.1f, -.2f}; through = to = {0, .1f}; return; }
    if (req.kind == SW_SPIN) { from = through = to = clampBox({1, T.y + bias.y}); return; }
    Vector2 n{-d.y, d.x};
    T = T + n * (bias.x * n.x + bias.y * n.y);
    if (d.y > .2f) T.y -= .2f;    // the real blade lifts ahead of its sideways travel
    T = clampBox(T);
    auto run = [&](Vector2 v) {   // how far along v until the box ends
        float m = 2;
        if (fabsf(v.x) > .01f) m = std::min(m, ((v.x > 0 ? 1 : -1) - T.x) / v.x);
        if (fabsf(v.y) > .2f) m = std::min(m, ((v.y > 0 ? 1 : -1) - T.y) / v.y);
        return std::max(m, .35f);
    };
    Vector2 back{-d.x, -d.y};
    if (phase == WINDUP) from = clampBox(T + back * run(back));
    through = T; to = clampBox(T + d * run(d));
    if (d.y > .2f) to.y = std::min(to.y, T.y + .4f);   // the arm lifts faster than it crosses: do not climb over the target
}
void Swinger::observe(const GameState& st, const Actor& me, const Actor* target) {
    if (!target) return;
    int hand = strikingHand(st, me);
    const WeaponEntity* e = hand >= 0 ? st.weapon(me.weapon[hand]) : nullptr;
    if (!e) return;
    Vector3 p = partPos(st, *target, req.part), a = e->x.pos, b = weaponTip(*e); float u;
    float d = segDist(p, a, b, u);
    if (d < best) best = d, bestErr = p - (a + (b - a) * u);
    for (int k = 0; k < PART_COUNT; k++) if (const Piece* q = st.piece(target->piece[k])) {
        Vector3 h = partInfo(target->body, (PartId)k).half;
        gap = std::min(gap, segDist(q->x.pos, a, b, u) - std::min({h.x, h.y, h.z}));
    }
}
void Swinger::step(const GameState& st, const Actor& me, const Actor* target, Vector2 guard, float dt, Intent& in) {
    int hand = strikingHand(st, me);
    const WeaponEntity* e = hand >= 0 ? st.weapon(me.weapon[hand]) : nullptr;
    const WeaponDef& def = weaponDef(e ? e->def : (uint16_t)0);
    float mass = swingMass(def);
    // Is the real weapon where we asked it to be?
    auto aligned = [&](Vector2 b, float tol) {
        if (!e) return true;
        Probe p(st, me, hand, me.pos, me.yaw, me.pitch, in.buttons, false);
        return dot(p.at(b).dir({0, 1, 0}), e->x.dir({0, 1, 0})) > cosf(tol);
    };
    t += dt; solveT -= dt;
    switch (phase) {
        case IDLE: blade = toward(blade, guard, 4.5f * dt); break;
        case WINDUP: {
            if (solveT <= 0) { solve(st, me, target, std::max(0.f, req.windup - t) + req.strike * .6f, in); solveT = .12f; }
            if (fresh) {       // crossing over in front of a close target would snag on it: go under or over
                fresh = false;
                if (target && req.kind <= SW_RISE_RIGHT && blade.x - from.x > .7f) via = true, viaAt = {blade.x * .5f, from.y < -.3f ? -1.f : 1.f};
            }
            Vector2 w = from;
            if (via) { w = viaAt; if (Vector2Distance(blade, w) < .25f) via = false; }
            blade = toward(blade, w, 8 * dt / mass);
            if (req.kind == SW_BASH) in.buttons |= B_BLOCK;
            bool there = Vector2Distance(blade, from) < .05f && aligned(from, .5f);
            if (t < req.windup || (!there && t < req.windup * 1.5f)) break;
            if (req.feint) {   // sell it, then come from the other side over the head
                req.feint = false; req.kind = mirrored(req.kind); req.windup = std::max(.24f, req.windup * .6f);
                t = 0; solveT = 0; via = true; viaAt = {0, 1}; break;
            }
            solve(st, me, target, req.strike * .7f, in);
            from = blade; phase = STRIKE; t = 0; best = gap = 9; strikes++;
            break;
        }
        case STRIKE: {
            float k = saturate(t / req.strike);
            float l1 = Vector2Distance(from, through), l2 = Vector2Distance(through, to), s = powf(k, 1.25f) * (l1 + l2);
            blade = s < l1 ? Vector2Lerp(from, through, s / std::max(.01f, l1)) : Vector2Lerp(through, to, (s - l1) / std::max(.01f, l2));
            if (k >= 1) { phase = FOLLOW; t = 0; }
            break;
        }
        case FOLLOW: {
            blade = to;
            float most = req.kind == SW_THRUST ? .26f : .18f + .16f * mass;
            if (t > most || (req.kind != SW_THRUST && t > .05f && aligned(to, .3f))) {
                phase = RECOVER; t = 0;
                lastGap = std::max(0.f, gap);
                if (target && best < 1.2f && gap > .03f && (req.kind <= SW_RISE_RIGHT)) {
                    float k = .45f / (def.length + .35f);
                    bias.y = std::clamp(bias.y * .95f + k * bestErr.y, -.4f, .4f);
                    if (req.kind >= SW_DOWN_LEFT) bias.x = std::clamp(bias.x * .9f + k * dot(bestErr, yawRight(me.yaw)), -.3f, .3f);
                    float ahead = dot(bestErr, yawForward(me.yaw));
                    rangeBias = std::clamp(rangeBias * .9f - .4f * ahead, -.45f, .15f);
                }
                lastMiss = best;
            }
            break;
        }
        case RECOVER:
            blade = toward(blade, guard, 3.2f * dt / mass);
            if (t > req.recover) phase = IDLE;
            break;
    }
    if (committed()) {
        if (!e) in.buttons |= B_ATTACK;          // fists
        if (req.power) in.buttons |= B_ATTACK;
        if (req.kind == SW_THRUST) in.buttons |= B_THRUST;
        if (req.kind == SW_BASH) in.buttons |= B_BLOCK | (phase == STRIKE ? B_KICK : 0);   // shield first, boot right behind it
        observe(st, me, target);
    }
    in.blade = blade;
}
