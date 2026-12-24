#include "gore/organs.h"

// ExtraDraw::key: bit 62 marks gore so that it never meets keys made from piece/weapon ids.
constexpr uint64_t KEY = 1ull << 62, KEY_LIB = KEY | 1ull << 40, KEY_SLOT = KEY | 2ull << 40;

int Organs::slot() {
    int best = 0; float score = -1;
    for (int k = 0; k < MAX; k++) {
        if (!o[k].on) return k;
        float s = o[k].age + (o[k].asleep ? 1000.f : 0) + (o[k].kind >= OG_UNIQUE ? 500.f : 0) - (o[k].rope >= 0 ? 1e6f : 0);
        if (s > score) { score = s; best = k; }
    }
    return best;
}
int Organs::spawnShape(OrganShape&& s, OrganKind k, Vector3 p, Quaternion q, Vector3 v, uint16_t actor) {
    int i = slot();
    Organ& x = o[i];
    uint32_t rev = x.rev;
    CpuMesh keep[OrganShape::PARTS];
    for (int j = 0; j < OrganShape::PARTS; j++) keep[j] = std::move(x.def[j]);
    x = Organ{};
    for (int j = 0; j < OrganShape::PARTS; j++) x.def[j] = std::move(keep[j]);
    x.rev = x.shapeRev = rev + 1; x.on = true; x.own = true; x.kind = k; x.shape = std::move(s);
    x.p = p; x.q = q; x.v = v; x.actor = actor;
    x.w = rng.unit() * rng.range(1, 7);
    x.wetness = x.shape.wet ? 1.f : 0.f;
    return i;
}
int Organs::spawn(OrganKind k, int var, Vector3 p, Quaternion q, Vector3 v, float scale, uint16_t actor) {
    OrganShape s = organShape(k, var);
    int i = spawnShape(std::move(s), k, p, q, v, actor);
    o[i].own = false; o[i].variant = (uint8_t)(var & (OG_VARIANTS - 1)); o[i].scale = scale;
    return i;
}
bool Organs::cut(int i, Vector3 n, float d, Vector3 kick) {
    OrganShape a, b; Vector3 oa, ob;
    Organ x0 = o[i];
    if (x0.generation >= 3 || !sliceOrgan(x0.shape, n, d / x0.scale, a, b, oa, ob)) return false;
    if (std::min(length(a.half), length(b.half)) < .006f) return false;
    Vector3 wn = Vector3RotateByQuaternion(normalize(n), x0.q);
    o[i].on = false;
    for (int k = 0; k < 2; k++) {
        Vector3 off = Vector3RotateByQuaternion((k ? ob : oa) * x0.scale, x0.q);
        int j = spawnShape(std::move(k ? b : a), x0.kind, x0.p + off, x0.q, x0.v + kick * (k ? 1.f : .7f) + wn * (k ? .5f : -.5f), x0.actor);
        o[j].scale = x0.scale; o[j].generation = (uint8_t)(x0.generation + 1); o[j].wetness = .8f; o[j].bloody = std::min(.5f, x0.bloody + .1f);
        o[j].w = x0.w + rng.unit() * 3; o[j].beat = k ? 0 : x0.beat * .5f;
    }
    return true;
}

void Organs::step(Organ& x, float h, const Ground& g, const BodyCol* bodies, int nb, Blood& blood) {
    Vector3 half = x.shape.half * x.scale;
    float R = std::max({half.x, half.y, half.z}), soft = x.shape.soft;
    Vector3 v0 = x.v;
    x.v.y -= 9.81f * h;
    x.v = x.v * (1 - .15f * h);
    x.p += x.v * h;
    float wl = length(x.w);
    if (wl > 25) { x.w = x.w * (25 / wl); wl = 25; }
    if (wl > 1e-4f) x.q = QuaternionNormalize(QuaternionMultiply(QuaternionFromAxisAngle(x.w / wl, wl * h), x.q));
    x.touching = false;
    float inertia = .4f * R * R * .8f + 1e-7f;     // per unit mass
    float hit = 0; Vector3 hitP{}, hitN{0, 1, 0};
    auto resolve = [&](Vector3 n, float dist, Vector3 surfV) {       // dist: centre to surface
        Vector3 ln = Vector3RotateByQuaternion(n, QuaternionInvert(x.q));
        Vector3 hl = half * ln; float sup = std::max(length(hl), 1e-5f);
        float sink = sup * .22f * soft;                              // soft things flatten against what they lie on
        float pen = sup - sink - dist;
        if (pen <= -.002f) return;
        if (pen > 0) x.p += n * std::min(pen, .8f * pen + .001f);
        Vector3 r = Vector3RotateByQuaternion(half * hl * (-1 / sup), x.q);
        r = r * (1 - .35f * soft);
        Vector3 vr = x.v + cross(x.w, r) - surfV; float vn = dot(vr, n);
        if (vn < 0) {
            if (-vn > hit) { hit = -vn; hitP = x.p - n * dist; hitN = n; }
            float rest = vn < -.6f ? (soft > .1f ? .12f : .34f) : 0;
            Vector3 rn = cross(r, n);
            float jn = -(1 + rest) * vn / (1 + dot(rn, rn) / inertia);
            Vector3 t = vr - n * vn; float tl = length(t);
            Vector3 J = n * jn;
            if (tl > 1e-5f) {
                t = t / tl; Vector3 rt = cross(r, t);
                float jt = std::min(tl / (1 + dot(rt, rt) / inertia), (soft > .1f ? .42f : .5f) * jn + .004f);
                J -= t * jt;
            }
            x.v += J; x.w += cross(r, J) / inertia;
        }
        x.touching = true;
        x.up = normalize(lerp(x.up, n, std::min(1.f, h * 14)));
    };
    Contact c[4]; int nc = g.contacts(x.p, R + .01f, c, 4);
    for (int k = 0; k < nc; k++) resolve(c[k].n, c[k].dist, {});
    if (x.age > .3f) for (int k = 0; k < nb; k++) {
        const BodyCol& b = bodies[k];
        if (x.age < 1.2f && b.actor == x.actor) continue;
        Vector3 d = x.p - b.x.pos; float rr = b.rad + R;
        if (dot(d, d) > rr * rr) continue;
        Vector3 p = x.p, n; float rs = std::min({half.x, half.y, half.z}) * 1.3f;
        if (!b.push(p, rs, n)) continue;
        x.p = lerp(x.p, p, .5f);
        Vector3 vb = b.velAt(x.p); float vn = dot(x.v - vb, n);
        if (vn < 0) { x.v -= n * vn; x.v += (vb - x.v) * .12f; x.w += cross(n, vb) * 2.f; if (-vn > 1) { hit = std::max(hit, -vn * .6f); hitP = x.p - n * rs; hitN = n; } }
    }
    if (x.touching) { float k = expf(-h * (soft > .1f ? 5.f : 2.2f)); x.w = x.w * k; }
    // flesh: squash spring along the contact normal, sway spring for the rest
    if (soft > 0) {
        if (hit > .4f) x.squashV += std::min(hit, 7.f) * 3.2f * soft;
        float want = x.touching ? .16f * soft : 0;
        x.squashV += ((want - x.squash) * 420 - x.squashV * 13) * h;
        x.squash = std::clamp(x.squash + x.squashV * h, -.28f, .55f);
        Vector3 acc = (x.v - v0) / h; float al = length(acc);
        if (al > 160) acc = acc * (160 / al);
        x.swayV += (acc * -.55f * soft - x.sway * 380 - x.swayV * 9) * h;
        x.sway += x.swayV * h;
        float sl = length(x.sway); if (sl > .45f) x.sway = x.sway * (.45f / sl);
    }
    x.age += h;
    float sp = length(x.v);
    // it leaves marks
    if (x.wetness > .02f && x.touching && hitN.y > -.5f) {
        if (hit > 1.0f) {
            blood.stamp(hitP, hitN, x.v, 1 + std::min(sp * .6f, 2.f), R * (.7f + .10f * std::min(hit, 6.f)) * (.5f + .5f * x.wetness), blood.colour(.35f));
            if (hit > 2.2f && R > .02f) for (int k = blood.scaled(5); k > 0; k--) { Vector3 u = rng.unit(); u.y = fabsf(u.y); blood.drop(hitP + hitN * .01f, u * rng.range(.5f, 1.8f) + x.v * .3f, rng.range(.0012f, .0035f)); }
            x.wetness *= .85f;
        }
        x.trail += sp * h;
        if (x.trail > R * .55f) { x.trail = 0; blood.stamp(x.p - x.up * R * .6f, x.up, x.v, 2.4f, R * .55f * (.4f + .6f * x.wetness), blood.colour(.3f)); x.wetness *= .93f; }
    }
    if (x.beat > 0 && x.kind == OG_HEART) {        // it has not got the message yet
        x.beat -= h; x.phase += h * (1.1f + .12f * x.beat);
        if (x.phase > 1) {
            x.phase -= 1; x.asleep = false;
            x.swayV += rng.unit() * 2.2f; x.squashV += 3.5f;
            if (x.touching) { x.v += Vector3{rng.range(-.25f, .25f), .35f, rng.range(-.25f, .25f)}; x.w += rng.unit() * 3; }
            Vector3 top = Vector3RotateByQuaternion({0, .085f * x.scale, 0}, x.q), jd = normalize(top);
            for (int k = blood.scaled(14); k > 0; k--) blood.drop(x.p + top, jd * rng.range(.6f, 1.9f) + x.v + rng.unit() * .25f, rng.range(.0015f, .004f), DK_BLOOD, rng.f() * .02f);
        }
    }
    bool calm = x.touching && sp < .06f && length(x.w) < .5f && fabsf(x.squashV) < .15f && length(x.swayV) < .15f && x.beat <= 0;
    x.quiet = calm ? x.quiet + h : 0;
    if (x.quiet > .35f) {
        x.asleep = true; x.v = x.w = {}; x.swayV = x.sway = {}; x.squashV = 0;
        if (x.wetness > .1f && R > .02f) { blood.stamp(x.p - x.up * std::min(R * .5f, .03f), x.up, {}, 1, R * 1.25f, blood.colour(.25f)); x.wetness = .05f; }
    }
    if (x.p.y < -6) x.on = false;
}

void Organs::deform(Organ& x) {
    float sq = x.squash; Vector3 sw = x.sway;
    bool flat = x.touching && x.shape.soft > .2f;
    if (x.shape.soft <= 0 || (!flat && fabsf(sq) < .015f && length(sw) < .012f)) { x.deformed = false; return; }
    Vector3 lu = Vector3RotateByQuaternion(x.up, QuaternionInvert(x.q)), ls = Vector3RotateByQuaternion(sw, QuaternionInvert(x.q));
    float key[4] = {sq, ls.x, ls.y, ls.z};
    float df = length(lu - x.defUp) + (flat ? 0.f : 1e-3f);
    for (int k = 0; k < 4; k++) df += fabsf(key[k] - x.defKey[k]);
    if (x.deformed && df < .010f) return;
    x.deformed = true; x.rev++;
    for (int k = 0; k < 4; k++) x.defKey[k] = key[k];
    x.defUp = lu;
    float a = 1 - sq, b = 1 / sqrtf(std::max(a, .3f));
    Vector3 half = x.shape.half; float sup = length(half * lu);
    ls = ls - lu * dot(ls, lu);
    float floorH = -sup * (1 - .22f * x.shape.soft), inv = 1 / std::max(sup, 1e-5f);
    for (int k = 0; k < x.shape.parts; k++) {
        const CpuMesh& s = *x.shape.mesh[k]; CpuMesh& d = x.def[k];
        d.v.resize(s.v.size()); d.i = s.i;
        for (size_t j = 0; j < s.v.size(); j++) {
            Vtx t = s.v[j];
            float hgt = dot(t.p, lu); Vector3 side = t.p - lu * hgt;
            float nh = dot(t.n, lu); Vector3 ns = t.n - lu * nh;
            float h2 = hgt * a, spread = b;
            if (flat) {                                          // the underside takes the shape of the floor
                float over = floorH - h2;
                float soften = sup * .10f;
                if (over > -soften) { float u = over + soften; h2 = floorH + soften * expf(-u / soften); spread *= 1 + .5f * std::min(u * inv, .5f); }
            }
            t.p = side * spread + lu * h2 + ls * (h2 * .9f);
            t.n = normalize(ns * a + lu * nh * b, t.n);
            d.v[j] = t;
        }
    }
}

void Organs::draw(std::vector<ExtraDraw>& out) {
    // Reshaping costs time per vertex and a GPU upload: in a massacre the organs take turns.
    int budget = 12000, k0 = cursor;
    for (int n = 0; n < MAX && budget > 0; n++) {
        Organ& x = o[(k0 + n) % MAX];
        if (!x.on || x.asleep) continue;
        cursor = (k0 + n + 1) % MAX;
        uint32_t was = x.rev;
        deform(x);
        if (x.rev != was) for (int j = 0; j < x.shape.parts; j++) budget -= (int)x.shape.mesh[j]->v.size();
    }
    for (int k = 0; k < MAX; k++) {
        Organ& x = o[k];
        if (!x.on) continue;
        float s = x.scale;
        if (x.beat > 0) { float t = x.phase; s *= 1 + .13f * (expf(-40 * (t - .08f) * (t - .08f)) + .6f * expf(-60 * (t - .32f) * (t - .32f))); }
        for (int j = 0; j < x.shape.parts; j++) {
            ExtraDraw d{};
            d.mesh = x.deformed ? &x.def[j] : x.shape.mesh[j].get();
            if (x.deformed) { d.key = KEY_SLOT | (uint64_t)k << 8 | (uint64_t)j; d.rev = x.rev; }
            else if (x.own) { d.key = KEY_SLOT | (uint64_t)k << 8 | 16u | (uint64_t)j; d.rev = x.shapeRev; }
            else { d.key = KEY_LIB | (uint64_t)x.kind << 8 | (uint64_t)x.variant << 4 | (uint64_t)j; d.rev = 1; }
            d.x = {x.p, x.q}; d.scale = s; d.bloody = x.bloody; d.tint = x.shape.tint[j]; d.wet = x.shape.wet;
            if (!d.mesh->empty()) out.push_back(d);
        }
    }
}
