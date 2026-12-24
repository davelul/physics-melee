// Weapon sweeps. Every blade edge, point and hammer head is followed from tick to tick through each body it meets.
// Cutting costs energy by the tissue actually crossed; that energy is taken out of the moving weapon.
#include "sim/damage.h"

namespace {
constexpr float FRIENDLY_PUSH = 1.5f;        // N*s given to a co-op partner by a blade that would have cut
constexpr float INFIGHTING = .35f;           // share of the energy enemies spend on each other
constexpr float BLUNT_WEIGHT = 1.55f;         // clubs land with the shoulder behind them
constexpr float FLAT_LEAD = .22f;            // cos of the angle where an edge stops biting and slaps instead

struct Body { uint32_t id; uint16_t actor; bool attached; Vector3 mid; float r; };
// Wrists give way in wild swings: past this speed only half of the extra counts.
float working(float v) { return v < 16 ? v : 16 + (v - 16) * .5f; }
enum BlowKind { BK_NONE, BK_CUT, BK_SLAP, BK_STAB, BK_BLUNT };
struct Blow { float t = 2; BlowKind kind = BK_NONE; uint32_t piece = 0; int zone = 0, track = -1; float s = 0; };

struct Swing {
    CombatState& c; SimWorld& w; float dt;
    WeaponEntity e; const WeaponDef* d; uint16_t holder;
    const std::vector<StrikeZone>* zones = nullptr;     // d->zones, then the shaft if the weapon has one
    Vector3 ball0{}, ball1{}; bool flail = false;
    float lunge = 0;                // m/s that an aimed thrust is worth even without a run-up
    float keep = 1, tMax = 1, bounce = 0;    // speed left, how far through the tick the weapon got

    Vector3 at(Vector3 lp, float t) const { return lerp(e.prevX.apply(lp), e.x.apply(lp), t); }
    void ends(const StrikeZone& z, float t, Vector3& a, Vector3& b) const {
        if (flail && z.type == Z_BLUNT) { a = b = lerp(ball0, ball1, t); return; }
        a = at(z.a, t); b = at(z.b, t);
    }
    // The same two points seen from a moving piece.
    void localEnds(const Piece& p, const StrikeZone& z, Vector3 q[4]) const {
        Vector3 a, b;
        ends(z, 0, a, b); q[0] = p.prevX.inv(a); q[1] = p.prevX.inv(b);
        ends(z, 1, a, b); q[2] = p.x.inv(a); q[3] = p.x.inv(b);
    }
    float sharp(const StrikeZone& z) const { return z.sharp * (e.durability <= 0 ? .4f : 1.f); }
    // Mass felt at a point when the weapon turns freely about its centre of mass, plus the arms behind it.
    float massAt(Vector3 lp, bool axial) const {
        const ActorSim* s = w.actorSim(holder);
        const bool aimed = s && s->aimed;            // a player puts his weight behind even a small knife
        const float force = sqrtf(s ? s->weaponForce : 1.f);
        float arm = (d->twoHanded ? .85f : aimed ? .55f : .5f) * std::clamp(d->mass, aimed ? .8f : 0.f, 1.f) * force;
        if (flail) return d->mass * .65f + .2f;
        if (axial) return d->mass + (aimed ? 2.f * force : arm * 2);
        float r = lp.y - d->com, I = d->mass * std::max(.01f, d->length * d->length) * .1f;
        return 1 / (1 / std::max(.1f, d->mass) + r * r / I) + arm;
    }
    float power(const Piece& p) const {
        const ActorSim* s = w.actorSim(holder);
        const Actor *h = w.st.actor(holder), *v = w.st.actor(p.actor);
        float k = s ? s->damageMul : 1.f;
        if (h && v && v->alive && p.attached && h->team == v->team && h != v) k *= INFIGHTING;
        return k;
    }
    void reward(const Piece& p, float work) {
        ActorSim* s = w.actorSim(holder); Actor* h = w.st.actor(holder); const Actor* v = w.st.actor(p.actor);
        if (s && h && v && s->lifesteal > 0 && v->alive && v->team != h->team) {
            float g = s->lifesteal * std::min(.4f, work / 160);
            h->blood = std::min(1.f, h->blood + g); c.act[holder].lastBlood = h->blood;
            c.act[holder].shock = std::max(0.f, c.act[holder].shock - g);
        }
    }
    void ghost(uint32_t piece) {
        for (auto& t : c.tracks) if (t.weapon == e.id && t.piece == piece) { t.mode = Track::GHOST; t.t = 0; t.haft = false; return; }
        Track t; t.mode = Track::GHOST; t.weapon = e.id; t.piece = piece; c.tracks.push_back(std::move(t));
    }
    void stopAt(float t, float back) { tMax = std::min(tMax, t); bounce = std::max(bounce, back); keep = 0; }
    void wear(float J, bool metal) {
        WeaponEntity* x = w.st.weapon(e.id);
        if (!x || x->durability <= 0 || J <= 0) return;
        float k = d->mat == M_OBSIDIAN || d->mat == M_BONE ? 3.f : d->mat == M_WOOD || d->mat == M_HORN ? 1.7f : 1.f;
        x->durability -= J * k * (metal ? 1.f : .15f) / 26000;
        if (x->durability <= 0) { x->durability = 0; w.emit({EV_WEAPON_BREAK, d->mat, 0, e.id, holder, x->x.pos, {}, {}, 1}); }
    }
    bool touching(const Piece& p) const {
        const PieceInj& in = c.inj[p.id];
        const BodyDef& b = bodyOf(w, p);
        for (auto& z : *zones) {
            Vector3 q[4]; localEnds(p, z, q);
            int n = std::clamp((int)(length(q[3] - q[2]) / .03f), 1, 50);
            float pad = z.type == Z_BLUNT ? z.radius + .02f : .006f;
            for (int k = 0; k <= n; k++) {
                Vector3 x = lerp(q[2], q[3], (float)k / n);
                if (x.x < in.lo.x - pad || x.y < in.lo.y - pad || x.z < in.lo.z - pad || x.x > in.hi.x + pad || x.y > in.hi.y + pad || x.z > in.hi.z + pad) continue;
                if (pieceSdf(b, p, x) < pad) return true;
            }
        }
        return false;
    }

    Blow detect(const Piece& p, const PieceInj& in, bool noHaft);
    void run(const std::vector<Body>& bodies);
    void strike(const Blow& b);
    void cut(Track& t, float t0);
    void stab(Track& t, float t0, float E);
    void finishCut(size_t track);
    void hold(Track& t);
    void updateWound(Track& t, const CutSite& s);
};

// How (and when, within this tick) does the weapon first meet this piece?
Blow Swing::detect(const Piece& p, const PieceInj& in, bool noHaft) {
    Blow best, slap;
    const BodyDef& b = bodyOf(w, p);
    for (int pass = 0; pass < 2; pass++) for (int zi = 0; zi < (int)(noHaft ? d->zones : *zones).size(); zi++) {   // points first
        const StrikeZone& z = (*zones)[zi];
        if ((z.type == Z_POINT) != (pass == 0)) continue;
        Vector3 q[4]; localEnds(p, z, q);
        if (z.type == Z_POINT) {
            Vector3 v = q[3] - q[1], ax = normalize(q[3] - q[2]);
            float l = length(v);
            if (l < (lunge > 0 ? .5f : 2.2f) * dt || dot(v, ax) < .62f * l) continue;
            float t = traceFlesh(b, p, in, q[1], q[3], 0);
            if (t <= 1 && t <= best.t + .08f) best = {t, BK_STAB, p.id, zi, -1, 1};
            continue;
        }
        float len = length(q[1] - q[0]);
        if (z.type == Z_BLUNT) {
            int n = len < .02f ? 0 : len < .12f ? 2 : 5;
            float pad = z.radius + (p.armorMesh ? .008f : 0);
            for (int k = 0; k <= n; k++) {
                float s = n ? (float)k / n : 0;
                Vector3 x = lerp(q[0], q[1], s), y = lerp(q[2], q[3], s), v = y - x;
                float l = length(v);
                if (l < 2.2f * dt) continue;
                float t = traceFlesh(b, p, in, x, y, pad);
                if (t >= best.t || (zi >= (int)d->zones.size() && best.kind)) continue;
                if (dot(v, skinNormal(b, p, x + v * t)) > -.2f * l) continue;   // sliding past or already leaving
                best = {t, BK_BLUNT, p.id, zi, -1, s};
            }
            continue;
        }
        // edge: which stretch of it passes the box at all?
        int n = std::clamp((int)(len / .018f), 4, 64);
        float t = 2, at = 0;
        for (int k = 0; k <= n; k++) {
            float s = (float)k / n, u = traceFlesh(b, p, in, lerp(q[0], q[1], s), lerp(q[2], q[3], s), 0);
            if (u < t) t = u, at = s;
        }
        if (t > 1) continue;
        Vector3 el = normalize(lerp(q[1] - q[0], q[3] - q[2], t)), v = lerp(q[2] - q[0], q[3] - q[1], at);
        float l = length(v), along = dot(v, el);
        if (l < 1e-5f || fabsf(along) > .92f * l) continue;     // sliding lengthwise: neither cut nor blow
        if (along > .72f * l && best.kind == BK_STAB) continue;
        Vector3 across = normalize(v - el * along);
        Vector3 out = length(z.out) > 0 ? z.out : Vector3{1, 0, 0};
        out = p.x.invDir(e.x.dir(out)); out = normalize(out - el * dot(out, el));
        float lead = dot(across, out);
        if (length(z.out) == 0) lead = fabsf(lead);
        if (lead > FLAT_LEAD || l < 2.5f * dt) { if (t < best.t && (best.kind != BK_STAB || t < best.t - .08f)) best = {t, BK_CUT, p.id, zi, -1, at}; }
        else if (t < slap.t) slap = {t, BK_SLAP, p.id, zi, -1, at};
    }
    return best.kind ? best : slap;
}

void Swing::run(const std::vector<Body>& bodies) {
    d = &weaponDef(e.def);
    auto& known = c.zones[e.def];
    if (known.empty()) {
        known = d->zones;
        float y = 1e9f;
        for (auto& z : d->zones) if (std::min(z.a.y, z.b.y) > 0) y = std::min({y, z.a.y, z.b.y});
        bool pole = d->cls == WC_AXE1H || d->cls == WC_AXE2H || d->cls == WC_MACE1H || d->cls == WC_HAMMER2H || d->cls == WC_SPEAR || d->cls == WC_POLEARM || d->cls == WC_SCYTHE;
        if (pole && y > .3f && y < 5) known.push_back({Z_BLUNT, {0, .16f, 0}, {0, y - .04f, 0}, {}, .014f, 0});
    }
    zones = &known;
    if (d->zones.empty() || length(e.x.pos - e.prevX.pos) > .7f) return;
    if (const ActorSim* s = w.actorSim(holder); s && s->aimed && s->thrustT > .10f && s->thrustT < .36f) {
        lunge = 5.2f * std::max(.4f, s->weaponForce);
        // the point may already lean on him from the wind-up; that must not be what saves him
        bool in = false;
        for (auto& t : c.tracks) in |= t.weapon == e.id && (t.mode == Track::STAB || t.mode == Track::STAB_STUCK);
        if (!in) std::erase_if(c.tracks, [&](auto& t) { return t.weapon == e.id && (t.mode == Track::GHOST || t.soft); });
    }
    if (d->cls == WC_FLAIL && length(e.flailHead) > 0) {
        auto it = c.flail.find(e.id);
        ball1 = e.flailHead; ball0 = it == c.flail.end() || length(it->second - ball1) > .8f ? ball1 : it->second;
        c.flail[e.id] = ball1; flail = true;
    }
    Vector3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    for (auto& z : *zones) for (int k = 0; k < 2; k++) {
        Vector3 a, b; ends(z, (float)k, a, b);
        Vector3 r{z.radius + .01f, z.radius + .01f, z.radius + .01f};
        for (Vector3 q : {a, b}) lo = Vector3Min(lo, q - r), hi = Vector3Max(hi, q + r);
    }
    std::vector<Blow> blows;
    const bool fast = length(at({0, d->length, 0}, 1) - at({0, d->length, 0}, 0)) > 4 * dt;
    const Actor* h = w.st.actor(holder);
    for (size_t k = 0; k < c.tracks.size(); k++) {
        Track& t = c.tracks[k];
        if (t.weapon == e.id && (t.mode == Track::CUT || t.mode == Track::STAB)) blows.push_back({0, t.mode == Track::CUT ? BK_CUT : BK_STAB, t.piece, t.zone, (int)k, 0});
    }
    for (auto& b : bodies) {
        if (b.mid.x + b.r < lo.x || b.mid.y + b.r < lo.y || b.mid.z + b.r < lo.z || b.mid.x - b.r > hi.x || b.mid.y - b.r > hi.y || b.mid.z - b.r > hi.z) continue;
        if (b.actor == holder && b.attached) continue;
        bool busy = false, noHaft = false;
        for (auto& t : c.tracks) if (t.weapon == e.id && t.piece == b.id) {
            if (t.haft) noHaft = true;
            else if (t.soft && fast) t.weapon = 0;        // it leaned on the body, now it swings
            else busy = true;
        }
        if (busy) continue;
        const Piece* p = w.st.piece(b.id);
        if (!p || length(p->x.pos - p->prevX.pos) > .7f) continue;
        Blow x = detect(*p, injOf(c, *p), noHaft);
        if (!x.kind) continue;
        const Actor* v = w.st.actor(b.actor);
        if (h && v && h->player >= 0 && v->player >= 0 && v->alive && b.attached) {
            bodyImpulse(w, b.id, at({0, d->length * .7f, 0}, x.t), normalize(e.vel) * FRIENDLY_PUSH);
            ghost(b.id);
            continue;
        }
        blows.push_back(x);
    }
    std::stable_sort(blows.begin(), blows.end(), [](const Blow& a, const Blow& b) { return a.t < b.t; });
    for (auto& b : blows) if (b.t <= tMax) strike(b);
    // hold() last: it speaks to the weapon after this tick's own losses
    float f = keep;
    if (tMax < 1 || keep <= 0) f = std::max(-.95f, -(1 - tMax) - bounce);   // run back to the point where it stopped
    if (f < .9995f) w.scaleWeaponVelocity(e.id, f, f);
    for (size_t k = 0; k < c.tracks.size(); k++)
        if (c.tracks[k].weapon == e.id && c.tracks[k].mode != Track::GHOST && c.tracks[k].mode != Track::CUT) hold(c.tracks[k]);
}

void Swing::strike(const Blow& b) {
    if (b.track >= 0) {
        if (c.tracks[b.track].mode == Track::CUT) cut(c.tracks[b.track], 0);
        else if (c.tracks[b.track].mode == Track::STAB) stab(c.tracks[b.track], 0, -1);
        return;
    }
    Piece* p = w.st.piece(b.piece);
    if (!p) return;
    for (auto& t : c.tracks) if (t.haft && t.weapon == e.id && t.piece == b.piece) t.weapon = 0;
    const bool haft = b.zone >= (int)d->zones.size();
    const StrikeZone& z = (*zones)[b.zone];
    Vector3 q[4]; localEnds(*p, z, q);
    Vector3 lp = lerp(lerp(q[0], q[1], b.s), lerp(q[2], q[3], b.s), b.t), lv = lerp(q[2] - q[0], q[3] - q[1], b.s) * (1 / dt);
    float speed = length(lv) * keep;
    if (b.kind == BK_STAB) speed = std::max(speed, lunge);     // from close up the whole body leans on the point
    Vector3 ld = normalize(lv), wd = p->x.dir(ld), wp = p->x.apply(lp);
    uint16_t victim = p->actor;
    const bool attached = p->attached;
    const PartId part = p->part;
    Vector3 onWeapon = flail ? Vector3{0, d->length, 0} : lerp(z.a, z.b, b.s);
    float m = massAt(onWeapon, b.kind == BK_STAB), E = .5f * m * working(speed) * working(speed) * power(*p);
    PieceInj& in = injOf(c, *p);
    if (attached && speed > 2) credit(w, victim, holder);
    const Actor* va = w.st.actor(victim);
    bool frozen = va && (va->status & ST_FROZEN) && E > 28;

    if (b.kind == BK_BLUNT || b.kind == BK_SLAP) {
        if (speed < 2.2f || E < 5) { ghost(b.piece); return; }
        float r = b.kind == BK_SLAP ? .03f : z.radius;
        float square = b.kind == BK_SLAP ? 1.f : .3f + .7f * std::max(0.f, -dot(ld, skinNormal(bodyOf(w, *p), *p, lp)));
        E *= square * square * (haft ? .3f + .5f * b.s : b.kind == BK_SLAP ? .45f : d->cls == WC_FIST || d->cls == WC_SHIELD ? 1.f : BLUNT_WEIGHT);
        Vector3 on = lp + ld * (b.kind == BK_SLAP ? 0 : z.radius);
        ghost(b.piece);
        if (haft) for (auto& t : c.tracks) if (t.weapon == e.id && t.piece == b.piece) t.haft = true;
        bodyImpulse(w, b.piece, wp, wd * (m * speed * square * (haft ? .5f : 1.1f)));
        ArmorHit a = strikeArmor(c, w, b.piece, on, ld, SK_BLUNT, E, r * 2, 0, r, e.id);
        if (a.covered) wear(E, true);
        reward(*w.st.piece(b.piece), a.passed);
        bluntTrauma(c, w, b.piece, p->x.apply(on), wd, a.passed, r, e.id, (!a.covered && b.kind == BK_BLUNT) || a.passed > 55);
        if (d->onHit && attached && !haft && E > 12) applyStatus(w, victim, d->onHit);
        if (haft) { keep *= .8f; return; }           // too close for the head: a shove with the shaft
        // light parts are swept aside, a trunk or a skull stops the weapon
        float give = isLimb(part) ? .55f : .25f;
        keep *= give * square + (1 - square);
        if (!isLimb(part) || d->mass < 1) stopAt(std::max(b.t, .02f), .12f);
        return;
    }
    if (speed < 1.8f && b.kind == BK_CUT) {     // the blade is only resting against the body
        Track t; t.mode = Track::STUCK; t.weapon = e.id; t.piece = b.piece; t.zone = b.zone; t.dir = ld; t.soft = true;
        t.anchorP = lp; t.anchorW = onWeapon; t.edge = normalize(q[3] - q[2]);
        c.tracks.push_back(std::move(t));
        return;
    }
    // armour first
    float span = b.kind == BK_STAB ? .03f : std::min(length(z.b - z.a), std::max(.05f, std::min({in.hi.x - in.lo.x, in.hi.y - in.lo.y, in.hi.z - in.lo.z})));
    ArmorHit a = strikeArmor(c, w, b.piece, lp, b.kind == BK_STAB ? normalize(q[3] - q[2]) : ld, b.kind == BK_STAB ? SK_STAB : SK_CUT, E, span, sharp(z), .03f, e.id);
    p = w.st.piece(b.piece);
    if (a.covered) {
        wear(a.absorbed, matIsMetal(armorDef(p->armor).mat) || !p->armor);
        if (!a.defeated) {
            bodyImpulse(w, b.piece, wp, wd * (m * speed));
            bluntTrauma(c, w, b.piece, wp, wd, a.passed, .03f, e.id, false);
            ghost(b.piece);
            stopAt(b.t, .3f);
            return;
        }
        float left = sqrtf(saturate(a.passed / std::max(E, 1e-3f)));
        bodyImpulse(w, b.piece, wp, wd * (m * speed * (1 - left)));
        keep *= left; E = a.passed;
    }
    if (d->onHit && attached && E > 6) applyStatus(w, victim, d->onHit);
    if (frozen) {
        w.emit({EV_CUT, M_BONE, 0, b.piece, e.id, wp, wd * speed, p->x.dir(normalize(cross(q[3] - q[2], lv))), E});
        shatterFrozen(c, w, b.piece, lp);
        ghost(b.piece); keep *= .6f;
        return;
    }
    Track t; t.weapon = e.id; t.piece = b.piece; t.zone = b.zone; t.anchorW = onWeapon;
    if (b.kind == BK_STAB) {
        t.mode = Track::STAB; t.entry = lp; t.dir = normalize(q[3] - q[2]);
        Vector3 x = p->x.invDir(e.x.dir({1, 0, 0}));
        t.edge = normalize(x - t.dir * dot(x, t.dir), normalize(cross(t.dir, {0, .8f, .6f})));
        stagger(c, w, victim, part, E * .5f, 1);
        c.tracks.push_back(std::move(t));
        size_t k = c.tracks.size() - 1;
        w.emit({EV_STAB, M_SKIN, (int16_t)part, b.piece, e.id, wp, wd * speed, wd * -1.f, E});
        stab(c.tracks[k], b.t, E);
        return;
    }
    t.edge = normalize(lerp(q[1] - q[0], q[3] - q[2], b.t));
    t.dir = normalize(ld - t.edge * dot(ld, t.edge));
    CutSite* s = makeSite(c, bodyOf(w, *p), *p, in, lp, t.edge, ld);
    if (!s) return;
    t.site = s->id;
    Vector3 n = p->x.dir(normalize(cross(t.edge, t.dir)));
    w.emit({EV_CUT, a.covered ? armorDef(p->armor).mat : M_SKIN, (int16_t)part, b.piece, e.id, wp, wd * speed, n, E});
    stagger(c, w, victim, part, E * .55f, 1);
    c.tracks.push_back(std::move(t));
    cut(c.tracks.back(), b.t);
}

void Swing::updateWound(Track& t, const CutSite& s) {
    if (t.cells.empty()) return;
    Wound x = gashOf(s, &t.cells, t.edge, t.dir);
    putWound(w, t.piece, x, t.hasWound ? &t.wound : nullptr);
    t.wound = x; t.hasWound = true;
}

void Swing::cut(Track& t, float t0) {
    Piece* p = w.st.piece(t.piece);
    if (!p) return;
    PieceInj& in = injOf(c, *p);
    CutSite* s = findSite(in, t.site);
    const size_t self = (size_t)(&t - c.tracks.data());
    if (!s) { ghost(t.piece); return; }
    const StrikeZone& z = (*zones)[t.zone];
    Vector3 q[4]; localEnds(*p, z, q);
    Vector3 el = normalize(q[3] - q[2]);
    float len = std::max(.01f, length(q[3] - q[2])), at = saturate(dot(in.mid - q[2], el) / len);
    Vector3 lv = lerp(q[2] - q[0], q[3] - q[1], at) * (1 / dt);
    float speed = length(lv) * keep, along = dot(lv, el);
    Vector3 across = lv - el * along;
    t.t += dt;
    if (dot(across, t.dir) < 0 && t0 == 0) { finishCut(self); return; }      // being pulled back
    Vector3 out = p->x.invDir(e.x.dir(length(z.out) > 0 ? z.out : Vector3{1, 0, 0}));
    float lead = saturate(fabsf(dot(normalize(across), normalize(out - el * dot(out, el)))));
    float bite = saturate((lead - .1f) / .45f) * .75f + .25f;               // a rolled wrist still cuts, just worse
    float slice = 1 + .4f * std::min(1.f, fabsf(along) / std::max(1e-3f, length(across)));
    const Actor* va = w.st.actor(p->actor);
    bool live = va && va->alive && p->attached;
    float cost = (live ? toughness(*va) : .75f) / std::max(.2f, sharp(z) * bite * slice);
    float m = massAt(lerp(z.a, z.b, at), false), E = .5f * m * working(speed) * working(speed) * power(*p);
    SweepResult r = sweepSite(*s, q[0], q[1], q[2], q[3], tMax, E, cost, &t.cells);
    Vector3 wd = p->x.dir(normalize(across)), wn = p->x.dir(s->n);
    if (r.area > 0) {
        Vector3 wp = p->x.apply(r.centre);
        float left = sqrtf(saturate(1 - r.work / std::max(E, 1e-4f)));
        bodyImpulse(w, t.piece, wp, wd * (m * speed * (1 - left) * .9f));
        keep *= left; t.spent += r.work; t.idle = 0;
        t.anchorP = r.centre; t.anchorW = e.x.inv(p->x.apply(lerp(q[2], q[3], saturate(dot(r.centre - q[2], el) / len))));
        wear(r.cm2[M_BONE] * 2, false);
        reward(*p, r.work);
        hurtTissue(c, w, t.piece, s, r.cm2, r.area * 1e-3f);
        if (va) w.weaken(p->actor, p->part, live ? std::max(.1f, .8f - r.work / 40) : 1);
        if (r.bone && !t.bone) { t.bone = true; w.emit({EV_CUT, M_BONE, (int16_t)p->part, t.piece, e.id, p->x.apply(r.firstBone), wd * speed, wn, r.work}); }
        updateWound(t, *s);
        bool open = t.wound.depth > .035f && t.wound.halfLen > .03f;
        if (open) for (Mat o : {M_GUT, M_STOMACH, M_LIVER, M_LUNG, M_BRAIN})
            if (s->done[o] > 6 && (p->part == P_BELLY || p->part == P_PELVIS || s->sumCut > .4f * s->sumAll)) spill(c, w, t.piece, o, t.wound.tip - t.dir * (t.wound.depth * .8f), wd * -1.f);
    } else t.idle += dt;

    if (siteReady(*s, p->part, false)) { finishCut(self); return; }
    float after = speed * (r.area > 0 ? sqrtf(saturate(1 - r.work / std::max(E, 1e-4f))) : 1);
    if (r.stopped || (r.area > 0 && after < 1.4f)) {
        if (siteReady(*s, p->part, true)) { finishCut(self); return; }
        Vector3 q0 = lerp(q[0], q[2], r.tStop), q1 = lerp(q[1], q[3], r.tStop);
        float k = t.cells.empty() ? at : saturate(dot(t.anchorP - q0, el) / len);
        t.anchorP = lerp(q0, q1, k); t.anchorW = lerp(z.a, z.b, k);
        stopAt(std::max(r.tStop, t0), 0);
        t.mode = Track::STUCK; t.t = 0;
        return;
    }
    if (t.idle > .02f && !touching(*p)) finishCut(self);
}

void Swing::finishCut(size_t k) {
    Track t = std::move(c.tracks[k]);
    c.tracks[k] = Track{}; c.tracks[k].mode = Track::GHOST; c.tracks[k].weapon = t.weapon; c.tracks[k].piece = t.piece;
    Piece* p = w.st.piece(t.piece);
    if (!p) return;
    CutSite* s = findSite(c.inj[t.piece], t.site);
    if (!s || t.cells.empty()) return;
    Vector3 v = e.vel + cross(e.angVel, p->x.apply(t.anchorP) - e.x.apply({0, d->com, 0}));
    w.emit({EV_CUT, M_MUSCLE, (int16_t)p->part, t.piece, e.id, p->x.apply(t.anchorP), v, p->x.dir(s->n), t.spent});
    if (siteReady(*s, p->part, true)) if (uint32_t nid = sever(c, w, t.piece, *s, v, true)) ghost(nid);
}

void Swing::stab(Track& t, float t0, float E) {
    Piece* p = w.st.piece(t.piece);
    if (!p) return;
    const StrikeZone& z = (*zones)[t.zone];
    Vector3 q[4]; localEnds(*p, z, q);
    Vector3 lv = (q[3] - q[1]) * (1 / dt);
    float speed = length(lv) * keep, ahead = dot(q[3] - t.entry, t.dir) - t.depth;
    t.t += dt;
    if (ahead + t.depth < -.01f || t.t > 1.3f) {       // out again
        if (t.hasWound) { w.emit({EV_STAB, M_MUSCLE, (int16_t)p->part, t.piece, e.id, p->x.apply(t.entry), p->x.dir(t.dir) * -4, p->x.dir(t.dir) * -1.f, t.spent * .5f}); c.inj[t.piece].open += .003f; }
        ghost(t.piece);
        return;
    }
    if (ahead < .001f || t.through) return;
    const Actor* va = w.st.actor(p->actor);
    float m = massAt(z.b, true);
    if (E < 0) E = .5f * m * working(speed) * working(speed) * power(*p);
    float width = d->cls == WC_DAGGER || d->cls == WC_THROWN ? .026f : d->cls == WC_MACE1H || d->cls == WC_HAMMER2H ? .03f : d->cls == WC_SPEAR || d->cls == WC_POLEARM ? .046f : .04f;
    width /= std::max(1.f, .75f * z.sharp);
    float e0 = E;
    StabResult r = stabTissue(c, w, t.piece, t.entry + t.dir * t.depth, t.dir, std::min(ahead, .25f), width, E, (va && va->alive && p->attached ? toughness(*va) : .75f) / std::max(.3f, sharp(z)));
    float left = sqrtf(saturate(E / std::max(e0, 1e-4f)));
    t.depth += r.depth; t.spent += e0 - E; t.through |= r.exited;
    if (r.bone && !t.bone) { t.bone = true; w.emit({EV_STAB, M_BONE, (int16_t)p->part, t.piece, e.id, p->x.apply(r.bonePos), p->x.dir(t.dir) * speed, p->x.dir(t.dir) * -1.f, e0 - E}); }
    keep *= left;
    reward(*p, e0 - E);
    wear((e0 - E) * .1f, false);
    bodyImpulse(w, t.piece, p->x.apply(t.entry), p->x.dir(t.dir) * (m * speed * (1 - left) * .8f));
    if (t.depth > .006f) {
        Wound x; x.kind = Wound::STAB; x.dir = t.dir; x.edge = t.edge; x.depth = t.depth; x.tip = t.entry + t.dir * t.depth;
        x.halfLen = width * .5f; x.width = std::max(.004f, width * .16f);
        putWound(w, t.piece, x, t.hasWound ? &t.wound : nullptr);
        t.wound = x; t.hasWound = true;
    }
    t.anchorP = t.entry + t.dir * t.depth; t.anchorW = z.b;
    if (!t.through && (E <= 0 || speed * left < 1.2f)) {
        float moved = std::max(1e-4f, length(q[3] - q[1]));
        stopAt(std::clamp(1 - (ahead - r.depth) / moved, t0, 1.f), 0);
        t.mode = Track::STAB_STUCK;
    }
}

// Flesh grips the blade: hard to move sideways, free to leave the way it came. Leaning on it saws deeper.
void Swing::hold(Track& t) {
    Piece* p = w.st.piece(t.piece);
    WeaponEntity* x = w.st.weapon(e.id);
    if (!p || !x) return;
    const Actor* va = w.st.actor(p->actor);
    const bool live = va && va->alive && p->attached, gliding = t.mode == Track::STAB, settling = t.t <= 0;
    t.t += gliding ? 0 : dt;
    Vector3 wp = x->x.apply(t.anchorW), ap = p->x.apply(t.anchorP), dir = p->x.dir(t.dir), err = ap - wp;
    if (gliding) { ap = wp; err = {}; }
    float in = -dot(err, dir);                       // > 0: deeper than the wound
    float depth = t.mode == Track::STUCK ? t.wound.depth : t.depth, limit = !live ? .15f : t.soft ? .25f : .7f;
    const bool grips = depth > .035f || t.bone;      // a scratch does not hold a sword, it only stops it for a moment
    if (live && !t.soft && !grips) limit = .28f;
    // a player winds up freely past whoever stands close, and wrenches the blade loose sooner
    if (const ActorSim* s = w.actorSim(holder); s && s->aimed) { if (t.soft) return; limit = std::min(limit, .30f); }
    if (!gliding && (-in > depth + .015f || t.t > limit || length(err) > .25f)) {
        if (t.hasWound) w.emit({t.mode == Track::STUCK ? EV_CUT : EV_STAB, M_MUSCLE, (int16_t)p->part, t.piece, e.id, ap, dir * -3, p->x.dir(cross(t.edge, t.dir)), t.spent * .3f});
        ghost(t.piece);
        t.soft = !grips;
        return;
    }
    if (!t.soft && !gliding) w.weaken(holder, e.hand ? P_HAND_L : P_HAND_R, grips ? .12f : .4f);
    if (settling && !gliding) return;                // this tick the weapon is already on its way back to the wound
    Vector3 rel = x->vel + cross(x->angVel, wp - x->x.apply({0, d->com, 0})) - w.pointVelocity(t.piece, wp);
    float vin = dot(rel, dir), m = std::max(.15f, massAt(t.anchorW, t.mode != Track::STUCK));
    if (t.mode == Track::STUCK && !t.soft && vin > .4f) {      // push-cut
        if (CutSite* s = findSite(c.inj[t.piece], t.site)) {
            const StrikeZone& z = (*zones)[t.zone];
            Vector3 q[4]; localEnds(*p, z, q);
            Vector3 el = normalize(q[3] - q[2]), a = t.anchorP - el * dot(t.anchorP - q[2], el), b = a + el * length(q[3] - q[2]);
            const float reach = .03f;
            SweepResult r = sweepSite(*s, a, b, a + t.dir * reach, b + t.dir * reach, 1, .3f * m * vin * vin * power(*p), (live ? toughness(*va) : .75f) / std::max(.2f, sharp(z)), &t.cells);
            if (r.area > 0) {
                t.anchorP += t.dir * (reach * r.tStop); t.spent += r.work; ap = p->x.apply(t.anchorP); err = ap - wp; in = -dot(err, dir);
                hurtTissue(c, w, t.piece, s, r.cm2, r.area * 1e-3f);
                updateWound(t, *s);
                if (siteReady(*s, p->part, false)) { finishCut((size_t)(&t - c.tracks.data())); return; }
            }
        }
    }
    if (!gliding && vin > 0) {
        float k = t.soft ? .5f : .12f;
        bodyImpulse(w, t.piece, wp, dir * std::min(5.f, m * vin * (1 - k) * .8f));
        w.scaleWeaponVelocity(e.id, k, k);
        rel = rel * k;
    }
    Vector3 want = (rel - dir * dot(rel, dir)) * (grips ? -.5f : -.12f);
    if (!gliding) want += dir * (vin < 0 ? -vin * .1f : 0) - dir * (std::clamp(in, 0.f, .06f) / dt * .35f);
    Vector3 J = want * (m * .6f);
    float l = length(J), cap = t.soft ? .6f : 5.f;
    if (l > cap) J = J * (cap / l);
    w.weaponImpulse(e.id, wp, J);
    bodyImpulse(w, t.piece, wp, J * -.8f);
}
}  // namespace

void combatStep(CombatState& c, SimWorld& w, float dt) {
    c.clock++;
    c.budget = 6;
    // forget what no longer exists
    if (c.clock % 64 == 0) {
        std::erase_if(c.inj, [&](auto& k) { return !w.st.piece(k.first); });
        std::erase_if(c.act, [&](auto& k) { return !w.st.actor(k.first); });
        std::erase_if(c.flail, [&](auto& k) { return !w.st.weapon(k.first); });
    }
    std::erase_if(c.tracks, [&](Track& t) { const WeaponEntity* e = w.st.weapon(t.weapon); return !e || !e->holder || !w.st.piece(t.piece); });

    std::vector<Body> bodies;
    bodies.reserve(w.st.pieces.size());
    for (auto& p : w.st.pieces) { if (!p.flesh) continue; PieceInj& in = injOf(c, p); bodies.push_back({p.id, p.actor, p.attached, p.x.apply(in.mid), in.radius + length(p.x.pos - p.prevX.pos)}); }

    std::vector<uint32_t> held;
    for (auto& e : w.st.weapons) if (e.holder) held.push_back(e.id);
    for (uint32_t id : held) {
        const WeaponEntity* e = w.st.weapon(id);
        if (!e || !e->holder) continue;
        Swing s{c, w, dt, *e, nullptr, e->holder};
        s.run(bodies);
        for (auto& t : c.tracks) if (t.weapon == id && t.mode == Track::GHOST) {
            t.t += dt;
            const Piece* p = w.st.piece(t.piece);
            if (!p || t.t > 1.2f || (t.t > .1f && !s.touching(*p))) t.weapon = 0;
        }
    }
    projectilesStep(c, w, dt);

    c.slowCd = std::max(0.f, c.slowCd - dt);
    if (c.slow > 0) {
        c.slow -= dt / std::max(.1f, w.st.timeScale);     // real seconds
        w.st.timeScale = c.slow <= 0 ? 1.f : c.slow < .13f ? 1 - .75f * (c.slow / .13f) : .25f;
    }
}
