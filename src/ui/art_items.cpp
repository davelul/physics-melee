#include "anatomy/anatomy.h"
#include "rogue/items.h"
#include "ui/art.h"
#include "world/arena.h"

namespace ui {
namespace {
// Orthographic software render of a mesh as an engraving: outlines where depth, normal or material breaks, hatching for shade.
struct Px { float z = -1e9f; Vector3 n{}; uint8_t surf = 255; uint8_t shade = 128; };
void engraveMesh(Canvas& c, const CpuMesh& m, Quaternion view, float tilt, float fit, float boost) {
    if (m.empty()) return;
    std::vector<Vector3> p(m.v.size()), n(m.v.size());
    Vector3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    float ct = cosf(tilt), st = sinf(tilt);
    for (size_t k = 0; k < p.size(); k++) {
        Vector3 q = m.v[k].p; q.x *= boost; q.z *= boost;
        q = Vector3RotateByQuaternion(q, view); Vector3 w = Vector3RotateByQuaternion(m.v[k].n, view);
        p[k] = {q.x * ct + q.y * st, -(-q.x * st + q.y * ct), q.z};      // x right, y down, z toward the eye
        n[k] = {w.x * ct + w.y * st, -(-w.x * st + w.y * ct), w.z};
        lo = Vector3Min(lo, p[k]); hi = Vector3Max(hi, p[k]);
    }
    const int SS = c.w <= 160 ? 3 : 2, W = c.w * SS, H = c.h * SS;
    V2 a0 = c.T.ap({-fit, -fit}) * (float)SS, a1 = c.T.ap({fit, fit}) * (float)SS;
    float s = std::min((a1.x - a0.x) / std::max(hi.x - lo.x, 1e-4f), (a1.y - a0.y) / std::max(hi.y - lo.y, 1e-4f));
    V2 mid = (a0 + a1) * .5f, cm{(lo.x + hi.x) / 2, (lo.y + hi.y) / 2};
    for (auto& q : p) q = {(q.x - cm.x) * s + mid.x, (q.y - cm.y) * s + mid.y, q.z * s};
    std::vector<Px> b((size_t)W * H);
    for (size_t t = 0; t + 2 < m.i.size(); t += 3) {
        uint32_t i0 = m.i[t], i1 = m.i[t + 1], i2 = m.i[t + 2];
        Vector3 A = p[i0], B = p[i1], C = p[i2];
        float ar = (B.x - A.x) * (C.y - A.y) - (B.y - A.y) * (C.x - A.x);
        if (fabsf(ar) < 1e-6f) continue;
        int x0 = std::max(0, (int)floorf(std::min({A.x, B.x, C.x}))), x1 = std::min(W - 1, (int)ceilf(std::max({A.x, B.x, C.x})));
        int y0 = std::max(0, (int)floorf(std::min({A.y, B.y, C.y}))), y1 = std::min(H - 1, (int)ceilf(std::max({A.y, B.y, C.y})));
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
            float X = x + .5f, Y = y + .5f;
            float u = ((B.x - X) * (C.y - Y) - (B.y - Y) * (C.x - X)) / ar, v = ((C.x - X) * (A.y - Y) - (C.y - Y) * (A.x - X)) / ar, w = 1 - u - v;
            if (u < 0 || v < 0 || w < 0) continue;
            float z = A.z * u + B.z * v + C.z * w; Px& q = b[(size_t)y * W + x];
            if (z <= q.z) continue;
            q = {z, n[i0] * u + n[i1] * v + n[i2] * w, m.v[i0].surf, m.v[i0].shade};
        }
    }
    const int R = std::max(1, (int)(SS * std::max(.55f, c.w / 190.f) + .5f));
    const float gap = std::max(3.2f, c.w / 34.f) * SS, zthr = std::max(3.f, .02f * c.w * SS);
    const Vector3 L = normalize({-.55f, -.6f, .58f});
    std::vector<Color> out((size_t)W * H, NONE);
    static const V2 dirs[8] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {.7f, .7f}, {-.7f, .7f}, {.7f, -.7f}, {-.7f, -.7f}};
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        const Px& q = b[(size_t)y * W + x]; bool full = q.surf != 255, ink = false;
        Vector3 nq = normalize(q.n, {0, 0, 1});
        for (V2 d : dirs) {
            int X = x + (int)lroundf(d.x * R), Y = y + (int)lroundf(d.y * R);
            const Px* o = X < 0 || Y < 0 || X >= W || Y >= H ? nullptr : &b[(size_t)Y * W + X];
            bool of = o && o->surf != 255;
            if (of != full) { ink = true; break; }
            if (full && (o->surf != q.surf || o->z - q.z > zthr || dot(normalize(o->n, {0, 0, 1}), nq) < .55f) && o->z >= q.z) { ink = true; break; }
        }
        if (!full && !ink) continue;
        Color col = PAPER_LT;
        if (ink) col = INK;
        else {
            if (nq.z < 0) nq = nq * -1.f;
            float l = saturate(dot(nq, L) * .6f + .4f) * (.55f + .45f * q.shade / 128.f), dark = 1 - l;
            switch (q.surf) {
                case SURF_GOLD: col = GILT_LT; break;
                case SURF_GLOW: col = GILT; dark *= .3f; break;
                case SURF_LEATHER: case SURF_HAIR: dark = dark * .7f + .42f; break;
                case SURF_WOOD: dark = dark * .8f + .2f; break;
                case SURF_CLOTH: dark = dark * .8f + .12f; break;
                case SURF_MAIL: dark = dark * .8f + .22f; break;
                case SURF_METAL: case SURF_METAL_CAP: dark = dark * 1.15f - .18f; break;
            }
            float f = (x + y * .8f) / gap, d = fabsf(f - floorf(f) - .5f) * 2;
            float g = (x * .8f - y) / gap, e = fabsf(g - floorf(g) - .5f) * 2;
            if (dark * 1.25f - .22f > d || dark * 1.3f - .85f > e) col = INK;
        }
        out[(size_t)y * W + x] = col;
    }
    for (int y = 0; y < c.h; y++) for (int x = 0; x < c.w; x++) {
        float r = 0, g = 0, bl = 0, al = 0;
        for (int j = 0; j < SS; j++) for (int i = 0; i < SS; i++) { Color k = out[(size_t)(y * SS + j) * W + x * SS + i]; if (k.a) { r += k.r; g += k.g; bl += k.b; al++; } }
        if (al > 0) c.blend(x, y, {(uint8_t)(r / al), (uint8_t)(g / al), (uint8_t)(bl / al), 255}, al / (SS * SS));
    }
}
void armorFallback(Canvas& c, const ArmorDef& d) {
    Eng e(c); e.seed = d.id;
    auto has = [&](PartId p) { return d.parts >> p & 1; };
    Color f = d.mat == M_GOLD ? GILT_LT : d.mat == M_LEATHER || d.mat == M_CLOTH ? PAPER_DK : NONE; float k = d.mat == M_LEATHER ? .7f : .45f;
    if (has(P_CHEST) || has(P_BELLY)) {
        e.shape(smooth({{-.3f, -.84f}, {-.14f, -.7f}, {.14f, -.7f}, {.3f, -.84f}, {.66f, -.7f}, {.56f, -.3f}, {.5f, .3f}, {.62f, .84f}, {-.62f, .84f}, {-.5f, .3f}, {-.56f, -.3f}, {-.66f, -.7f}}, true), k, f);
        e.stroke({{0, -.68f}, {0, .5f}}); for (float y : {.34f, .5f, .66f}) e.stroke({{-.52f, y}, {0, y + .06f}, {.52f, y}});
    } else if (has(P_HEAD)) drawMotif(c, MO_HELM);
    else if (has(P_FOOT_L) || has(P_SHIN_L)) drawMotif(c, MO_BOOT);
    else if (has(P_THIGH_L)) for (float s : {-1.f, 1.f}) { e.shape(smooth({{s * .12f, -.8f}, {s * .7f, -.8f}, {s * .6f, .3f}, {s * .56f, .8f}, {s * .2f, .8f}, {s * .16f, .3f}}, true), k, f); e.stroke({{s * .18f, .4f}, {s * .6f, .4f}}); }
    else if (has(P_PELVIS)) { e.shape({{-.6f, -.5f}, {.6f, -.5f}, {.86f, .7f}, {-.86f, .7f}}, k, f); for (int i = -2; i <= 2; i++) e.stroke({{i * .22f, -.4f}, {i * .32f, .7f}}); }
    else drawMotif(c, MO_HAND);
}
}  // namespace

void drawWeapon(Canvas& c, uint16_t id, float ang) {
    const WeaponDef& d = weaponDef(id);
    if (d.cls == WC_FIST) { drawMotif(c, MO_HAND); return; }
    CpuMesh m = buildWeaponMesh(id);
    if (m.empty()) { drawMotif(c, MO_SWORD); return; }
    Vector3 lo, hi; m.bounds(lo, hi);
    if (d.cls == WC_SHIELD) { engraveMesh(c, m, quatYaw(PI - .4f), 0, .9f, 1); return; }
    float w = std::max(hi.x - lo.x, hi.z - lo.z), l = hi.y - lo.y;
    float boost = d.cls == WC_BOW || d.cls == WC_CROSSBOW ? 1.f : std::clamp(l / (w * 6), 1.2f, 2.3f);
    engraveMesh(c, m, d.cls == WC_CROSSBOW ? QuaternionMultiply(QuaternionFromAxisAngle({1, 0, 0}, .5f), quatYaw(.6f)) : quatYaw(-.45f), ang, .97f, boost);
}
void drawArmor(Canvas& c, uint16_t id) {
    const ArmorDef& d = armorDef(id);
    BodyDef b; CpuMesh m;
    for (int p = 0; p < PART_COUNT; p++) if (d.parts >> p & 1)
        if (auto a = buildArmor(b, (PartId)p, id)) {
            Vector3 o = partInfo(b, (PartId)p).centre;
            // spread a pair of gloves or boots less than the real body does
            if (!(d.parts & (1u << P_CHEST | 1u << P_BELLY | 1u << P_PELVIS)) && fabsf(o.x) > .01f) o.x = o.x > 0 ? .1f : -.1f;
            m.append(*a, {o, {0, 0, 0, 1}});
        }
    if (m.empty()) armorFallback(c, d);
    else engraveMesh(c, m, QuaternionMultiply(QuaternionFromAxisAngle({1, 0, 0}, .12f), quatYaw(-.45f)), 0, .92f, 1);
}
}  // namespace ui
