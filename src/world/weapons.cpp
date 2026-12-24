#include "rogue/items.h"
#include "world/arena.h"
#include "world/kit.h"
#include <tuple>
#include <type_traits>
// Weapon models are derived from the strike zones: edges run along the edge zones, points end at the point zones and blunt
// heads fill the blunt zones. `look` only picks the dressing. Numbers follow WeaponLook in rogue/items.h.
using namespace mk;

namespace {
enum { SW_CROSS, SW_FALCHION, SW_VIKING, SW_RAPIER, SW_EXECUTIONER, SW_MOON, SW_WAVY, SW_BONESAW, SW_OBSIDIAN, SW_ICE, SW_EMBER, SW_VAMPIRE, SW_ROYAL, SW_ZWEI };
enum { DAG_RONDEL, DAG_SEAX, DAG_CLEAVER, DAG_NEEDLE, DAG_SERPENT };
enum { AX_HAND, AX_BEARDED, AX_DANE, AX_DOUBLE, AX_WOOD, AX_BUTCHER };
enum { MA_CLUB, MA_FLANGED, MA_SPIKED, MA_HAMMER, MA_PAN, MA_FISH, MA_ARM };
enum { HA_BEAK, HA_MAUL, HA_ANVIL, HA_SAINT, HA_METEOR, HA_BELL, HA_LEG };
enum { FL_WOOD, FL_BALL, FL_SPIKED };
enum { SP_LEAF, SP_FORK, SP_WINGED, SP_TRIDENT };
enum { PO_HALBERD, PO_GLAIVE, PO_BARDICHE };
enum { BO_SHORT, BO_LONG, BO_WAR, BO_STORM, XB_LIGHT = 0, XB_SIEGE = 1 };
enum { SH_BUCKLER, SH_ROUND, SH_KITE, SH_TOWER, SH_LID };
enum { TH_KNIFE, TH_AXE, TH_JAVELIN };

const Quaternion QX = quatAxis({1, 0, 0}, PI / 2);    // +Y -> +Z
const Quaternion QZ = quatAxis({0, 0, 1}, -PI / 2);   // +Y -> +X
uint8_t metalOf(const WeaponDef& d) {
    switch (d.mat) {
        case M_GOLD: return SURF_GOLD; case M_WOOD: return SURF_WOOD; case M_STONE: case M_OBSIDIAN: return SURF_STONE;
        case M_BONE: case M_HORN: return SURF_BONE; default: return SURF_METAL;
    }
}
float lerpf(float a, float b, float t) { return a + (b - a) * t; }
float ss(float a, float b, float x) { float t = saturate((x - a) / (b - a)); return t * t * (3 - 2 * t); }

// ---- hilts ---------------------------------------------------------------------------------------------------------
CpuMesh grip(float y0, float y1, float r, uint8_t surf = SURF_LEATHER, float turn = .013f) {
    int n = std::max(3, (int)((y1 - y0) / turn));
    std::vector<V2> p{{r * .8f, y0}};
    for (int k = 0; k < n; k++) {
        float a = y0 + (y1 - y0) * k / n, h = (y1 - y0) / n, u = (k + .5f) / n, b = r * (1 + .12f * sinf(u * PI));
        p.push_back({b * .88f, a + h * .08f}); p.push_back({b, a + h * .5f}); p.push_back({b * .88f, a + h * .92f});
    }
    p.push_back({r * .8f, y1});
    CpuMesh m = lathe(p, 8, surf, 30, PI / 8, 1.12f, .85f, 120);
    tintBy(m, [&](const Vtx& v) { return sqrtf(v.p.x * v.p.x / 1.25f + v.p.z * v.p.z / .72f) < r * .92f ? .5f : 1.f; });
    return m;
}
CpuMesh wheelPommel(float y, float r, uint8_t surf) {
    CpuMesh m = lathe({{r * .45f, -r * .5f}, {r * .55f, -r * .42f}, {r * .85f, -r * .36f}, {r, -r * .2f}, {r, r * .2f}, {r * .85f, r * .36f}, {r * .55f, r * .42f}, {r * .45f, r * .5f}}, 12, surf, 25);
    return moved(m, {{0, y, 0}, QX});
}
CpuMesh knob(float y, float r, uint8_t surf, int seg = 8) { return moved(lathe({{r * .4f, -r}, {r * .85f, -r * .6f}, {r, -r * .1f}, {r * .8f, r * .5f}, {r * .45f, r * .8f}, {r * .5f, r}}, seg, surf, 28), at({0, y, 0})); }
CpuMesh lobedPommel(float y, float r, uint8_t surf) {
    CpuMesh m = moved(box({r * 1.5f, r * .3f, r * .55f}, r * .15f, surf), at({0, y + r * .6f, 0}));
    for (int k = -1; k <= 1; k++) m.append(ball({r * .55f, r * (k ? .7f : .95f), r * .5f}, 8, 6, surf), at({k * r * .85f, y + r * .1f, 0}));
    return m;
}
CpuMesh crossGuard(float y, float half, float th, uint8_t surf, float droop = 0, float flare = 1.35f) {
    std::vector<Ring> rg;
    for (int k = 0; k <= 8; k++) {
        float u = k / 4.f - 1, a = fabsf(u), h = th * (1 + (flare - 1) * a * a), z = th * (1.05f - .25f * a), x = u * half, yy = y + droop * a * a, b = th * .35f;
        rg.push_back({{x, yy - h, z - b}, {x, yy - h, -z + b}, {x, yy - h + b, -z}, {x, yy + h - b, -z}, {x, yy + h, -z + b}, {x, yy + h, z - b}, {x, yy + h - b, z}, {x, yy - h + b, z}});
    }
    Soup s; s.loft(rg, surf, 135);
    return s.done(25) + moved(box({th * 1.7f, th * 1.35f, th * 1.35f}, th * .4f, surf, 140), at({0, y, 0}));
}
CpuMesh discGuard(float y, float r, float th, uint8_t surf) { return moved(lathe({{r * .9f, -th}, {r, -th * .4f}, {r, th * .4f}, {r * .9f, th}}, 14, surf, 25), at({0, y, 0})); }
CpuMesh spike(V3 a, V3 b, float r, uint8_t surf, float flat = 1, V3 side = {0, 0, 1}) {   // four-sided, ridge toward `side`
    CpuMesh m = lathe({{r * .7f, 0}, {r, length(b - a) * .12f}, {0, length(b - a)}}, 4, surf, 12, 0, 1, 1, 135);
    for (auto& v : m.v) v.p.x *= flat;
    recalcNormals(m, 12);
    V3 up = normalize(b - a), x = normalize(cross(up, side), {1, 0, 0});
    return moved(m, {a, quatFromUpSide(up, x)});
}

// ---- blades --------------------------------------------------------------------------------------------------------
struct Blade {
    float y0 = .07f, y1 = 1, tipX = 0, tipLen = .1f;
    std::function<float(float)> xl, xr;      // edges as functions of y
    bool cutL = true, cutR = true;           // sharp sides; the other one is a flat spine
    float t0 = .0042f, t1 = .0026f;          // half thickness at base and near the tip
    float bev = .5f;                         // bevel share of the width: .5 = diamond section
    float fw = 0, fd = .0016f, fend = .6f;   // fuller half width (share), depth, end (share of length)
    bool square = false;                     // no point: ends in a flat, thin edge
    float tipPow = 1.7f;
    int n = 20;
    uint8_t surf = SURF_METAL, face = 128, bevel = 158, groove = 78;
    CpuMesh build() const {
        std::vector<float> ys;
        for (int k = 0; k <= n; k++) ys.push_back(lerpf(y0, y1 - (square ? 0 : tipLen), (float)k / n));
        if (!square) for (int k = 1; k <= 7; k++) ys.push_back(y1 - tipLen + tipLen * (1 - powf(1 - k / 7.f, 1.5f)));
        std::vector<Ring> rg;
        for (float y : ys) {
            float u = saturate((y - y0) / (y1 - y0)), t = t0 + (t1 - t0) * u, l = xl(y), r = xr(y);
            if (!square && y > y1 - tipLen) {
                float s = saturate((y - y1 + tipLen) / tipLen), k = std::max(0.f, 1 - powf(s, tipPow));
                l = tipX + (l - tipX) * k; r = tipX + (r - tipX) * k; t *= std::min(1.f, sqrtf(k) * 1.15f);
            }
            float w = r - l, fl = l + w * (cutL ? bev : .0f), fr = r - w * (cutR ? bev : .0f);
            if (fl > fr) fl = fr = (fl + fr) * .5f;
            float mid = (fl + fr) * .5f, g = std::min(fw * w, (fr - fl) * .5f), dp = fw > 0 ? std::min(fd, t * .8f) * (1 - ss(fend - .06f, fend, u)) : 0;
            float tl = cutL ? 0 : t * .7f, tr = cutR ? 0 : t * .7f;
            rg.push_back({{r, y, tr}, {fr, y, t}, {mid + g, y, t}, {mid, y, t - dp}, {mid - g, y, t}, {fl, y, t}, {l, y, tl},
                          {l, y, -tl}, {fl, y, -t}, {mid - g, y, -t}, {mid, y, -t + dp}, {mid + g, y, -t}, {fr, y, -t}, {r, y, -tr}});
        }
        Soup s;
        const uint8_t col[14] = {bevel, face, groove, groove, face, bevel, face, bevel, face, groove, groove, face, bevel, face};
        for (size_t k = 0; k + 1 < rg.size(); k++) for (int j = 0; j < 14; j++) { int q = (j + 1) % 14; s.quad(rg[k][j], rg[k][q], rg[k + 1][q], rg[k + 1][j], surf, col[j]); }
        s.cap(rg.front(), true, surf); s.cap(rg.back(), false, surf);
        return s.done(9);
    }
};
std::function<float(float)> taper(float y0, float y1, float a, float b, float pow = 1) { return [=](float y) { return a + (b - a) * powf(saturate((y - y0) / (y1 - y0)), pow); }; }

// ---- heads -----------------------------------------------------------------------------------------------------------
// Axe bit: a plate that thins from the eye to an edge running a -> b at the zone. pb/pt: how late bottom/top flare out.
CpuMesh axeBit(V3 a, V3 b, float sign, float eyeX, float ey0, float ey1, float th, float pb, float pt, float bulge, uint8_t surf) {
    if (a.y > b.y) std::swap(a, b);
    const int NV = 8, NU = 7;
    static const float U[NU + 1] = {0, .16f, .32f, .5f, .68f, .82f, .92f, 1};
    std::vector<std::vector<V3>> f(NU + 1), g(NU + 1);
    for (int i = 0; i <= NU; i++) {
        float u = U[i], t = th * powf(1 - u, .8f) * .75f + .0035f * (1 - ss(.82f, 1, u));
        if (i == NU) t = 0;
        for (int j = 0; j <= NV; j++) {
            float v = (float)j / NV, w = 2 * v - 1;
            float ex = lerpf(fabsf(a.x), fabsf(b.x), v) + bulge * (.45f - w * w);
            float ey = lerpf(a.y, b.y, v), y0 = lerpf(ey0, ey1, v), sp = lerpf(pb, pt, v);
            float x = lerpf(eyeX, ex, u), y = y0 + (ey - y0) * powf(u, sp);
            f[i].push_back({sign * x, y, t}); g[i].push_back({sign * x, y, -t});
        }
    }
    Soup s;
    for (int i = 0; i < NU; i++) {
        uint8_t c = i >= NU - 2 ? 165 : i == 0 ? 105 : 126;
        for (int j = 0; j < NV; j++) { s.quad(f[i][j], f[i + 1][j], f[i + 1][j + 1], f[i][j + 1], surf, c); s.quad(g[i][j], g[i][j + 1], g[i + 1][j + 1], g[i + 1][j], surf, c); }
        s.quad(f[i][0], g[i][0], g[i + 1][0], f[i + 1][0], surf, 110); s.quad(f[i][NV], f[i + 1][NV], g[i + 1][NV], g[i][NV], surf, 140);
    }
    for (int j = 0; j < NV; j++) s.quad(f[0][j], f[0][j + 1], g[0][j + 1], g[0][j], surf, 100);
    return s.done(10);
}
CpuMesh eyeSocket(float y0, float y1, float r, uint8_t surf) { return lathe({{r * .85f, y0}, {r, y0 + .008f}, {r, y1 - .008f}, {r * .85f, y1}}, 8, surf, 25, PI / 8, 1.15f, 1, 118); }
CpuMesh shaft(float y0, float y1, float r, uint32_t seed, uint8_t surf = SURF_WOOD) {
    Rng g(seed);
    std::vector<V2> p{{r * .8f, y0}, {r, y0 + r * .5f}};
    int n = std::max(2, (int)((y1 - y0) / .22f));
    for (int k = 1; k < n; k++) p.push_back({r * g.range(.93f, 1.05f), y0 + (y1 - y0) * k / n});
    p.push_back({r, y1 - r * .5f}); p.push_back({r * .75f, y1});
    return lathe(p, 8, surf, 40, PI / 8);
}
CpuMesh ferrule(float y0, float y1, float r, uint8_t surf = SURF_METAL) { return lathe({{r * .92f, y0}, {r * 1.12f, y0 + .004f}, {r * 1.12f, y1 - .004f}, {r * .92f, y1}}, 8, surf, 20, PI / 8, 1, 1, 135); }
CpuMesh langets(float y0, float y1, float r) {
    CpuMesh b = box({r * .38f, (y1 - y0) * .5f, .0022f}, .001f, SURF_METAL), m;
    for (int k = 0; k < 2; k++) {
        m.append(b, at({0, (y0 + y1) * .5f, (k ? -1.f : 1.f) * (r + .001f)}));
        for (int j = 0; j < 3; j++) m.append(ball({.005f, .005f, .004f}, 6, 4, SURF_METAL, 160), at({0, lerpf(y0, y1, .15f + .35f * j), (k ? -1.f : 1.f) * (r + .003f)}));
    }
    return m;
}
CpuMesh hammerHead(float x0, float x1, float y, float r, uint8_t surf, bool waffle) {
    auto sec = [&](float x, float s) { float a = r * s, b = a * .62f; return Ring{{x, y - a, b}, {x, y - b, a}, {x, y + b, a}, {x, y + a, b}, {x, y + a, -b}, {x, y + b, -a}, {x, y - b, -a}, {x, y - a, -b}}; };
    Soup s;
    float w = x1 - x0;
    s.loft({sec(x0, .62f), sec(x0 + w * .25f, .7f), sec(x1 - w * .35f, .72f), sec(x1 - w * .22f, 1), sec(x1 - .005f, 1), sec(x1, .88f)}, surf, 128);
    CpuMesh m = s.done(18);
    if (waffle) for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++)
        if (!i || !j) m.append(cone({x1 - .001f, y + i * r * .5f, j * r * .5f}, {x1 + r * .32f, y + i * r * .5f, j * r * .5f}, r * .24f, 4, surf, 10, 150));
    return m;
}
CpuMesh ballHead(float r, int look, uint32_t seed) {   // centred at the origin
    if (look == 2) {
        CpuMesh m = ball({r * .8f, r * .8f, r * .8f}, 10, 7, SURF_METAL, 115);
        const float g = 1.618034f;
        for (V3 p : {V3{0, 1, g}, V3{0, -1, g}, V3{0, 1, -g}, V3{0, -1, -g}, V3{1, g, 0}, V3{-1, g, 0}, V3{1, -g, 0}, V3{-1, -g, 0}, V3{g, 0, 1}, V3{-g, 0, 1}, V3{g, 0, -1}, V3{-g, 0, -1}}) {
            p = normalize(p); m.append(cone(p * (r * .7f), p * (r * 1.45f), r * .24f, 5, SURF_METAL, 15, 155));
        }
        return m;
    }
    (void)seed;
    CpuMesh m = lathe({{r * .35f, -r}, {r * .8f, -r * .68f}, {r, -r * .2f}, {r, r * .2f}, {r * .8f, r * .68f}, {r * .35f, r}}, 10, SURF_METAL, 20);
    m.append(tube([&] { std::vector<V3> c; for (int k = 0; k < 14; k++) { float a = 2 * PI * k / 14; c.push_back({cosf(a) * r, 0, sinf(a) * r}); } return c; }(), r * .13f, 5, SURF_METAL, true, 150));
    return m;
}
CpuMesh ringLoop(V3 c, V3 axis, float R, float r, int n, uint8_t surf) {
    std::vector<V3> p; Quaternion q = quatTo(axis);
    for (int k = 0; k < n; k++) { float a = 2 * PI * k / n; p.push_back(c + Vector3RotateByQuaternion({cosf(a) * R, 0, sinf(a) * R}, q)); }
    return tube(p, r, 5, surf, true);
}
CpuMesh wraps(float y0, float y1, float r, int n, uint8_t surf = SURF_LEATHER) { CpuMesh m; for (int k = 0; k < n; k++) { float y = lerpf(y0, y1, (k + .5f) / n), h = (y1 - y0) / n * .5f; m.append(lathe({{r * .95f, y - h}, {r * 1.2f, y - h * .4f}, {r * 1.2f, y + h * .4f}, {r * .95f, y + h}}, 8, surf, 25, PI / 8, 1, 1, 115)); } return m; }

struct Maker {
    const WeaponDef& d;
    CpuMesh m;
    std::vector<const StrikeZone*> E, P, B;
    uint8_t metal;
    explicit Maker(const WeaponDef& w) : d(w), metal(metalOf(w)) {
        for (auto& z : d.zones) (z.type == Z_EDGE ? E : z.type == Z_POINT ? P : B).push_back(&z);
    }
    void add(const CpuMesh& o, V3 p = {}) { m.append(o, at(p)); }
    template <class X, class = std::enable_if_t<std::is_same_v<X, Xform>>> void add(const CpuMesh& o, const X& x) { m.append(o, x); }
    float pommelY(float def) const { for (auto* z : B) if (z->a.y < -.02f) return -(z->a.y + z->b.y) * .5f; return def; }
    float pommelR(float def) const { for (auto* z : B) if (z->a.y < -.02f) return z->radius; return def; }
    // where the second hand slides on axes, hammers and poles (offhandY in sim/pose.cpp)
    CpuMesh upperGrip(float r) const {
        float z0 = d.length; for (auto& z : d.zones) if (z.a.y > .1f) z0 = std::min(z0, std::min(z.a.y, z.b.y));
        float hi = std::clamp(z0 - .12f, .14f, .46f) + .05f, lo = std::max(.12f, hi - .30f);
        return wraps(lo, hi, r, std::max(2, (int)((hi - lo) / .026f)));
    }
    // main point = the highest one near the axis
    const StrikeZone* top() const { const StrikeZone* t = nullptr; for (auto* z : P) if (fabsf(z->b.y - z->a.y) > fabsf(z->b.x - z->a.x) && (!t || z->b.y > t->b.y)) t = z; return t; }

    void sword() {
        const bool two = d.twoHanded;
        const StrikeZone* e = E.empty() ? nullptr : E[0];
        const StrikeZone* t = top();
        float e0 = e ? e->a.y : .1f, e1 = e ? e->b.y : d.length, tipY = t ? t->b.y : std::max(e1, d.length);
        float g = std::min(e0 - .012f, two ? .115f : .072f), py = pommelY(two ? .25f : .1f), pr = pommelR(.024f);
        bool single = e && fabsf(e->out.x) > .3f && d.look != SW_OBSIDIAN;
        Blade b;
        b.y0 = g; b.y1 = tipY; b.surf = metal; b.tipX = t ? t->b.x : 0;
        float w0 = two ? .026f : .023f, w1 = two ? .0165f : .0165f;
        uint8_t hilt = metal == SURF_GOLD ? SURF_GOLD : SURF_METAL;
        bool plainGrip = true;
        if (single) {   // edge exactly on the zone line with a slight belly, spine behind it
            float x0 = e->a.x, x1 = e->b.x, bow = d.look == SW_MOON ? -.010f : .006f, wa = .034f, wb = .03f;
            if (d.look == SW_FALCHION) { wa = .036f; wb = .062f; }
            if (d.look == SW_BONESAW) { wa = .055f; wb = .05f; bow = 0; }
            if (d.look == SW_MOON) { wa = .031f; wb = .022f; }
            b.cutL = false; b.bev = .42f; b.tipLen = d.look == SW_MOON ? .13f : .1f; b.fw = .16f; b.fend = .55f; b.t0 = .0045f; b.t1 = .0034f;
            b.xr = [=](float y) { float u = std::clamp((y - e0) / (e1 - e0), -.3f, 1.08f); return x0 + (x1 - x0) * u + bow * 4 * u * (1 - u); };
            auto R = b.xr;
            b.xl = [=, look = d.look](float y) { float u = saturate((y - e0) / (e1 - e0)); return R(y) - lerpf(wa, wb, look == SW_FALCHION ? powf(u, 1.6f) : u); };
            b.tipPow = 2.2f;
        } else { b.xl = taper(g, tipY, -w0, -w1); b.xr = taper(g, tipY, w0, w1); b.tipLen = two ? .13f : .1f; b.fw = .13f; b.bev = .33f; }

        switch (d.look) {
            case SW_CROSS: default:
                add(crossGuard(g - .008f, two ? .105f : .082f, .0075f, hilt, two ? 0.f : .012f)); add(wheelPommel(-py, pr, hilt)); break;
            case SW_FALCHION:
                b.groove = 100; add(crossGuard(g - .008f, .07f, .007f, hilt, -.012f, 1.6f)); add(knob(-py, .02f, hilt)); break;
            case SW_VIKING:
                b.xl = taper(g, tipY, -.028f, -.021f); b.xr = taper(g, tipY, .028f, .021f); b.fw = .26f; b.bev = .24f; b.fend = .82f; b.tipLen = .09f;
                add(box({.052f, .010f, .013f}, .004f, hilt), {0, g - .009f, 0}); add(lobedPommel(-py - .004f, pr * .95f, hilt)); break;
            case SW_RAPIER: {
                b.xl = taper(g, tipY, -.0125f, -.0055f); b.xr = taper(g, tipY, .0125f, .0055f); b.t0 = .0048f; b.t1 = .003f; b.fw = .12f; b.fend = .3f; b.tipLen = .16f;
                CpuMesh cup = lathe({{.012f, -.018f}, {.03f, -.016f}, {.05f, .002f}, {.055f, .022f}, {.0515f, .022f}, {.046f, .006f}, {.028f, -.010f}, {.012f, -.012f}}, 14, hilt, 30);
                add(cup, {0, g - .004f, 0}); add(crossGuard(g - .024f, .115f, .0045f, hilt, 0, 1.8f));
                add(tube(bezier({.045f, g - .012f, 0}, {.085f, g - .05f, 0}, {.06f, -py + .02f, 0}, {.008f, -py + .008f, 0}, 9), .0042f, 6, hilt));
                add(tube(bezier({.045f, g, .012f}, {.07f, g + .05f, .02f}, {.03f, g + .06f, .01f}, {.006f, g + .045f, 0}, 7), .0035f, 5, hilt));
                add(tube(bezier({-.045f, g, -.012f}, {-.07f, g + .05f, -.02f}, {-.03f, g + .06f, -.01f}, {-.006f, g + .045f, 0}, 7), .0035f, 5, hilt));
                add(knob(-py, .019f, hilt, 10)); break;
            }
            case SW_EXECUTIONER:
                b.square = true; b.y1 = std::max(e1, d.length); b.xl = [=](float y) { return -.034f + .010f * ss(b.y1 - .02f, b.y1, y); }; b.xr = [=](float y) { return .034f - .010f * ss(b.y1 - .02f, b.y1, y); };
                b.n = 26; b.fw = .13f; b.bev = .3f; b.fend = .45f; b.t0 = .004f; b.t1 = .0022f;
                add(crossGuard(g - .008f, .095f, .009f, hilt, 0, 1.1f)); add(knob(-py, .031f, hilt, 6)); break;
            case SW_MOON:
                b.groove = 105; add(discGuard(g - .005f, .042f, .004f, hilt)); add(ferrule(-py - .01f, -py + .014f, .016f, hilt)); break;
            case SW_WAVY: {
                float rw = two ? .025f : .022f;
                auto wave = [=](float y) { return .0085f * ss(e0 - .01f, e0 + .05f, y) * sinf((y - e0) * 2 * PI / .105f); };
                b.n = 62; b.xl = [=](float y) { return -(rw - .006f * saturate((y - g) / (tipY - g))) + wave(y); }; b.xr = [=](float y) { return (rw - .006f * saturate((y - g) / (tipY - g))) + wave(y); };
                b.fw = .12f; b.fend = .35f;
                add(crossGuard(g - .008f, two ? .15f : .09f, .008f, hilt, .03f, 1.7f)); add(ringLoop({0, g + .01f, .028f}, {0, 1, 0}, .026f, .004f, 12, hilt)); add(ringLoop({0, g + .01f, -.028f}, {0, 1, 0}, .026f, .004f, 12, hilt));
                add(hooks(e0 - .03f, .055f, hilt)); add(knob(-py, .027f, hilt, 10)); break;
            }
            case SW_BONESAW: {
                float ex = e->a.x;
                b.square = true; b.y1 = d.length; b.n = 56; const float L = d.length; b.bev = .16f; b.fw = 0; b.t0 = b.t1 = .0025f; b.cutL = false;
                b.y0 = .07f; b.xr = [=](float y) { float k = (y - e0) / (L - e0) * 56; return ex - (((int)(k + .5f)) & 1 ? .010f : 0.f) * (y > e0 - .005f ? 1.f : 0.f); };
                b.xl = [=](float y) { return -.012f + .02f * ss(L - .08f, L, y); };
                add(box({.008f, (d.length - .1f) * .5f, .007f}, .002f, SURF_METAL, 100), {-.014f, .06f + (d.length - .06f) * .5f, 0});   // stiff back
                // pistol grip with a loop
                add(extrude({{-.03f, .1f}, {-.026f, .05f}, {-.02f, -.05f}, {-.036f, -.1f}, {-.005f, -.112f}, {.022f, -.085f}, {.018f, -.03f}, {.026f, .05f}, {.045f, .1f}}, -.013f, .013f, .005f, SURF_WOOD, 25));
                for (float y : {-.05f, .03f}) for (float z : {-.013f, .013f}) add(ball({.006f, .006f, .003f}, 7, 4, SURF_METAL, 160), {0, y, z});
                plainGrip = false; break;
            }
            case SW_OBSIDIAN: {
                float ex = .05f; for (auto* z : E) ex = fabsf(z->a.x);
                float body = ex - .021f; Rng r(d.id);
                add(extrude({{-.017f, -.12f}, {.017f, -.12f}, {.016f, .08f}, {body, e0 - .05f}, {body + .004f, e1 - .02f}, {body * .7f, d.length - .015f}, {0, d.length}, {-body * .7f, d.length - .015f}, {-body - .004f, e1 - .02f}, {-body, e0 - .05f}, {-.016f, .08f}}, -.0105f, .0105f, .004f, SURF_WOOD, 25));
                int n = std::max(3, (int)((e1 - e0) / .062f));
                for (int k = 0; k < n; k++) for (float s : {-1.f, 1.f}) {
                    float a = lerpf(e0, e1, (float)k / n) + .003f, c = lerpf(e0, e1, (k + 1.f) / n) - .003f, h = c - a;
                    Soup q; V3 A{s * (body - .006f), a, 0}, F{s * (body - .006f), c, 0}, R0{s * (ex - .003f * r.f()), a + h * .12f, 0}, R1{s * ex, a + h * r.range(.4f, .6f), 0}, R2{s * (ex - .004f * r.f()), c - h * .1f, 0};
                    for (float z : {-1.f, 1.f}) { V3 M{s * (body + .006f), a + h * r.range(.35f, .65f), z * .006f}; V3 l[5] = {A, R0, R1, R2, F};
                        for (int j = 0; j < 5; j++) { V3 x = l[j], y = l[(j + 1) % 5]; if (z < 0) std::swap(x, y); q.tri(M, x, y, SURF_STONE, (uint8_t)(j & 1 ? 45 : 85)); } }
                    add(q.done(5));
                }
                for (float y : {e0 + .1f, e0 + .28f, e1 - .1f}) if (y < e1) for (float z : {-1.f, 1.f}) { add(moved(box({.017f, .017f, .002f}, .001f, SURF_WOOD, 70), {{0, y, z * .011f}, quatAxis({0, 0, 1}, PI / 4)})); }
                add(grip(-.09f, .08f, .017f)); add(wheelPommel(-.115f, .024f, SURF_WOOD)); return;
            }
            case SW_ICE: {
                Rng r(d.id);
                std::vector<Ring> rg; int n = 9;
                for (int k = 0; k <= n; k++) {
                    float u = (float)k / n, y = lerpf(g, tipY - .04f, u), w = lerpf(.032f, .015f, u);
                    float a = w * (k & 1 ? 1.18f : .84f), c = w * (k & 1 ? .84f : 1.18f), z = lerpf(.011f, .006f, u), o = r.range(-.006f, .006f);
                    rg.push_back({{a, y, 0}, {o + .003f, y + r.range(-.012f, .012f), z}, {-c, y, 0}, {o - .003f, y + r.range(-.012f, .012f), -z}});
                }
                rg.push_back(Ring(4, V3{0, tipY, 0}));
                Soup s; s.loft(rg, SURF_METAL, 165); CpuMesh k = s.done(4); for (size_t t3 = 0; t3 < k.v.size(); t3++) k.v[t3].shade = (uint8_t)r.range(135, 200);
                add(k);
                for (auto [x, y, q] : {std::tuple{.095f, .06f, .017f}, {-.09f, .075f, .016f}, {.055f, .085f, .012f}, {-.05f, .09f, .012f}, {.06f, -.035f, .010f}, {-.055f, -.04f, .009f}}) add(spike({x * .1f, g - .01f, 0}, {x, g + y - .01f, 0}, q, SURF_METAL));
                add(spike({0, -py + .02f, 0}, {.012f, -py - .06f, 0}, .02f, SURF_METAL)); add(ball({.022f, .02f, .019f}, 5, 4, SURF_METAL, 170), {0, -py + .02f, 0});
                add(grip(-py + .02f, g - .01f, .0145f)); return;
            }
            case SW_EMBER: {
                b.face = 38; b.bevel = 74; b.fw = 0; b.xl = taper(g, tipY, -.03f, -.02f); b.xr = taper(g, tipY, .03f, .02f); b.bev = .34f; b.t0 = .0055f; b.t1 = .004f;
                Rng r(d.id);
                for (float z : {-1.f, 1.f}) {
                    std::vector<V3> path; float x = 0, zz = 0;
                    for (float y = g + .02f; y < tipY - .11f; y += .035f) {
                        x = std::clamp(-x * .4f + r.range(-.013f, .013f), -.011f, .011f); float u = (y - g) / (tipY - g); zz = z * (lerpf(.0055f, .004f, u) + .0002f);
                        path.push_back({x, y, zz});
                        if (r.chance(.55f)) { float q = r.chance(.5f) ? -1.f : 1.f; add(tube({{x, y, zz}, {x + q * .008f, y + .012f, zz}, {x + q * .0125f, y + .03f, zz * .97f}}, {.0016f, .0013f, .0004f}, 4, SURF_GLOW)); }
                    }
                    path.push_back({0, tipY - .07f, zz * .9f});
                    add(tube(path, {.0024f}, 4, SURF_GLOW));
                }
                for (float s : {-1.f, 1.f}) { add(tube(bezier({0, g - .008f, 0}, {s * .05f, g - .015f, 0}, {s * .08f, g + .005f, 0}, {s * .1f, g + .05f, 0}, 7), {.012f, .012f, .011f, .01f, .009f, .007f, .004f, .001f}, 6, SURF_METAL, false, 30, 60)); }
                add(ball({.012f, .012f, .012f}, 6, 4, SURF_GLOW), {0, g - .008f, .012f}); add(ball({.012f, .012f, .012f}, 6, 4, SURF_GLOW), {0, g - .008f, -.012f});
                add(knob(-py, .024f, SURF_METAL, 5)); break;
            }
            case SW_VAMPIRE: {
                b.xl = [=](float y) { return -(.025f - .010f * (y - g) / (tipY - g)) - .005f * sinf(std::min(PI, (y - g) * 7)); }; b.xr = [x = b.xl](float y) { return -x(y); };
                b.fw = .2f; b.fd = .0034f; b.fend = .86f; b.bev = .28f; b.groove = 14; b.tipLen = .17f; b.t0 = .0055f; b.t1 = .0035f; b.n = 26;
                for (float s : {-1.f, 1.f}) {   // bat-wing guard with thorns
                    add(tube(bezier({0, g - .01f, 0}, {s * .04f, g - .035f, 0}, {s * .09f, g - .02f, 0}, {s * .105f, g + .045f, 0}, 8), {.010f, .010f, .009f, .008f, .007f, .006f, .005f, .003f, .0005f}, 6, SURF_METAL, false, 40, 90));
                    add(spike({s * .045f, g - .018f, 0}, {s * .062f, g + .028f, 0}, .006f, SURF_METAL)); add(spike({s * .075f, g - .015f, 0}, {s * .102f, g - .045f, 0}, .006f, SURF_METAL));
                    add(spike({s * .02f, g + .03f, 0}, {s * .046f, g + .065f, 0}, .006f, SURF_METAL));
                }
                add(moved(skull(.042f, 9, false), {{0, -py, 0}, quatAxis({1, 0, 0}, PI)})); add(ball({.011f, .015f, .010f}, 6, 5, SURF_GLOW), {0, g - .006f, .006f}); add(ball({.011f, .015f, .010f}, 6, 5, SURF_GLOW), {0, g - .006f, -.006f}); break;
            }
            case SW_ROYAL: {
                b.surf = SURF_METAL; b.xl = taper(g, tipY, -.033f, -.021f); b.xr = taper(g, tipY, .033f, .021f); b.fw = .11f; b.fend = .7f; b.t0 = .0055f; b.t1 = .0034f;
                add(crossGuard(g - .012f, .14f, .011f, SURF_GOLD, .022f, 1.5f));
                for (int k = -2; k <= 2; k++) { float h = k == 0 ? .075f : abs(k) == 1 ? .055f : .045f; float x = k * .026f; add(spike({x, g - .006f, .008f}, {x * 1.25f, g + h, .012f}, .010f, SURF_GOLD)); add(spike({x, g - .006f, -.008f}, {x * 1.25f, g + h, -.012f}, .010f, SURF_GOLD)); add(ball({.006f, .006f, .006f}, 6, 4, SURF_GOLD, 160), {x * 1.25f, g + h, .012f}); add(ball({.006f, .006f, .006f}, 6, 4, SURF_GOLD, 160), {x * 1.25f, g + h, -.012f}); }
                for (float s : {-1.f, 1.f}) add(ball({.02f, .02f, .017f}, 8, 6, SURF_GOLD, 145), {s * .145f, g + .01f, 0});
                // orb and small crown as pommel
                add(ball({pr, pr, pr}, 10, 7, SURF_GOLD, 140), {0, -py, 0}); add(ringLoop({0, -py, 0}, {0, 1, 0}, pr, .004f, 12, SURF_GOLD)); add(spike({0, -py - pr * .8f, 0}, {0, -py - pr * 1.7f, 0}, .012f, SURF_GOLD));
                for (float y : {-.02f, -.17f}) add(ferrule(y - .008f, y + .008f, .0175f, SURF_GOLD)); break;
            }
            case SW_ZWEI:
                b.xl = taper(g, tipY, -.027f, -.0185f); b.xr = taper(g, tipY, .027f, .0185f); b.fw = .13f; b.fend = .4f; b.tipLen = .12f;
                add(crossGuard(g - .008f, .165f, .008f, hilt, -.02f, 1.9f)); add(ringLoop({0, g - .004f, .03f}, {0, 1, 0}, .028f, .0042f, 12, hilt)); add(ringLoop({0, g - .004f, -.03f}, {0, 1, 0}, .028f, .0042f, 12, hilt));
                add(hooks(e0 - .035f, .062f, hilt)); add(lathe({{.012f, -.03f}, {.02f, -.02f}, {pr * .85f, 0}, {.018f, .02f}, {.014f, .03f}}, 8, hilt, 25), {0, -py, 0}); break;
        }
        add(b.build());
        if (plainGrip) add(grip(-py + pr * .75f, g - .006f, two ? .0155f : .0145f));
    }
    static CpuMesh hooks(float y, float w, uint8_t surf) {   // parierhaken on the ricasso
        CpuMesh h = extrude({{.0f, y - .022f}, {.026f, y - .016f}, {w * .7f, y}, {w, y + .03f}, {w * .62f, y + .018f}, {.03f, y + .014f}, {.0f, y + .022f}}, -.0035f, .0035f, .0015f, surf, 20);
        return h + scaled(h, {-1, 1, 1});
    }
    void dagger() {
        const StrikeZone* e = E.empty() ? nullptr : E[0]; const StrikeZone* t = top();
        float e0 = e ? e->a.y : .09f, e1 = e ? e->b.y : d.length * .8f, tipY = t ? t->b.y : d.length, py = pommelY(.075f);
        Blade b; b.y0 = std::min(e0 - .008f, .05f); b.y1 = tipY; b.tipX = t ? t->b.x : 0; b.n = 10; b.surf = SURF_METAL;
        float g = b.y0;
        switch (d.look) {
            case DAG_RONDEL: default:
                b.xl = taper(g, tipY, -.013f, -.008f); b.xr = taper(g, tipY, .013f, .008f); b.tipLen = .2f; b.tipPow = 1.2f; b.t0 = .0048f; b.t1 = .004f;
                add(discGuard(g - .004f, .033f, .005f, SURF_METAL)); add(discGuard(-py, .031f, .005f, SURF_METAL)); add(ball({.012f, .006f, .012f}, 8, 4, SURF_METAL), {0, -py - .005f, 0}); break;
            case DAG_SEAX: {
                float x = e->a.x; b.cutL = false; b.bev = .4f; b.xr = [=](float) { return x; }; b.xl = [=](float y) { return x - .034f + .012f * ss(e1 - .1f, e1, y); }; b.tipLen = .1f; b.tipPow = 1.2f; b.fw = .1f; b.fend = .6f;
                add(ferrule(g - .02f, g, .0165f, SURF_GOLD)); add(ferrule(-py - .006f, -py + .012f, .017f, SURF_GOLD)); break;
            }
            case DAG_CLEAVER: {
                float x = e->a.x; b.square = true; b.y1 = d.length; b.cutL = false; b.bev = .22f; b.t0 = b.t1 = .0025f; b.n = 14; const float L = d.length;
                b.xr = [=](float y) { return .016f + (x - .016f) * ss(e0 - .035f, e0, y); }; b.xl = [=](float y) { return -.016f + .012f * ss(e1 - .03f, L, y); };
                add(ferrule(g - .014f, g + .004f, .017f)); add(knob(-py, .019f, SURF_WOOD, 8)); add(cyl(.007f, -.0032f, .0032f, 8, SURF_LEATHER, .001f, 10), Xform{{.0f, d.length - .035f, 0}, QX}); break;
            }
            case DAG_NEEDLE:
                b.xl = taper(.05f, tipY, -.0068f, -.003f); b.xr = taper(.05f, tipY, .0068f, .003f); b.y0 = g = .05f; b.t0 = .0065f; b.t1 = .003f; b.tipLen = .1f;
                add(crossGuard(g - .006f, .045f, .0055f, SURF_METAL, 0, 1.3f)); add(ball({.014f, .014f, .014f}, 8, 6, SURF_METAL), {0, -py, 0}); break;
            case DAG_SERPENT: {
                float x0 = e->a.x, x1 = e->b.x; b.surf = SURF_BONE; b.cutL = false; b.bev = .45f;
                b.xr = [=](float y) { float u = saturate((y - e0) / (e1 - e0)); return x0 + (x1 - x0) * u + .009f * sinf(u * 2 * PI) + .008f; };
                b.xl = [x = b.xr](float y) { return x(y) - .026f; }; b.n = 20; b.tipLen = .13f;
                // two fangs beside the blade
                for (float s : {-1.f, 1.f}) add(tube(bezier({s * .02f, g, 0}, {s * .045f, g + .02f, 0}, {s * .045f, g + .05f, 0}, {s * .028f, g + .075f, 0}, 5), {.007f, .0065f, .0055f, .004f, .0025f, .0004f}, 6, SURF_BONE));
                add(ball({.03f, .013f, .018f}, 8, 6, SURF_METAL, 90), {0, g - .008f, 0}); add(tube(bezier({0, -py + .015f, 0}, {0, -py - .03f, 0}, {.035f, -py - .03f, 0}, {.03f, -py, 0}, 7), {.013f, .012f, .011f, .009f, .007f, .004f, .002f, .0005f}, 6, SURF_BONE)); break;
            }
        }
        if (b.tipLen > tipY - g - .02f) b.tipLen = (tipY - g) * .6f;
        add(b.build());
        add(grip(-py + .008f, g - .004f, .0135f, d.look == DAG_CLEAVER || d.look == DAG_SEAX ? SURF_WOOD : SURF_LEATHER, .016f));
    }
    float tail() const { return d.twoHanded ? -.32f : -.09f; }
    void axe() {
        float r = d.twoHanded ? .0175f : .0145f, topY = 0;
        for (auto* z : E) topY = std::max(topY, std::max(z->a.y, z->b.y));
        for (auto* z : B) if (z->a.y > 0) topY = std::max(topY, z->a.y);
        float eyeTop = 0;
        for (auto* z : E) {
            float lo = std::min(z->a.y, z->b.y), hi = std::max(z->a.y, z->b.y), h = hi - lo, s = z->out.x < -.3f ? -1.f : 1.f;
            float e0, e1, pb = 1.6f, pt = 1.6f, th = .013f, bl = .012f;
            switch (d.look) {
                case AX_BEARDED: e1 = hi - h * .06f; e0 = hi - h * .36f; pb = 3.2f; pt = 1.4f; bl = .014f; break;
                case AX_DANE: e0 = lo + h * .32f; e1 = hi - h * .3f; pb = 2.1f; pt = 2.3f; th = .009f; bl = .026f; break;
                case AX_DOUBLE: e0 = lo + h * .3f; e1 = hi - h * .3f; pb = pt = 2.2f; bl = .024f; break;
                case AX_WOOD: e0 = lo + h * .08f; e1 = hi - h * .08f; pb = pt = 1; th = .024f; bl = .006f; break;
                case AX_BUTCHER: e0 = lo + h * .1f; e1 = hi - h * .1f; pb = pt = .35f; th = .008f; bl = .010f; break;
                default: e0 = lo + h * .28f; e1 = hi - h * .1f; pb = 1.9f; pt = 1.2f; break;
            }
            add(axeBit(z->a, z->b, s, r * .6f, e0, e1, th, pb, pt, bl, metal));
            add(eyeSocket(e0 - .006f, e1 + .006f, r * 1.35f, metal));
            eyeTop = std::max(eyeTop, e1);
            if (d.look == AX_BUTCHER) for (float u : {.12f, .5f, .88f}) for (float q : {-1.f, 1.f}) add(ball({.011f, .011f, .006f}, 8, 4, SURF_METAL, 165), {fabsf(z->a.x) * .28f, lerpf(lo, hi, u), q * .008f});
        }
        for (auto* z : B) if (z->a.y > .05f) add(hammerHead(-r * .5f, std::max(r, fabsf(z->a.x) + z->radius * .7f), 0, z->radius * .95f, metal, false), Xform{{0, z->a.y, 0}, quatYaw(PI)});
        float y1 = eyeTop + (d.look == AX_DOUBLE ? .05f : .02f), y0 = tail();
        add(shaft(y0, y1, r, d.id));
        if (d.look == AX_DOUBLE) add(spike({0, y1 - .012f, 0}, {0, y1 + .07f, 0}, .015f, metal));
        if (d.look == AX_BEARDED || d.look == AX_DANE) add(langets(eyeTop - .3f > .05f ? eyeTop - .3f : .1f, eyeTop - .12f, r * .9f));
        if (d.look == AX_HAND || d.look == AX_WOOD) add(knob(y0, r * 1.4f, SURF_WOOD));
        else { add(grip(d.twoHanded ? -.09f : y0 + .01f, .085f, r * 1.08f)); if (d.twoHanded) add(upperGrip(r)); add(ferrule(y0 - .004f, y0 + .02f, r)); }
    }
    void mace() {
        const StrikeZone* z = B.empty() ? nullptr : B[0];
        for (auto* q : B) if (q->a.y > .05f) { z = q; break; }
        float lo = z ? std::min(z->a.y, z->b.y) : d.length * .7f, hi = z ? std::max(z->a.y, z->b.y) : d.length, R = z ? z->radius : .05f, r = .0135f, y0 = tail();
        switch (d.look) {
            case MA_CLUB: {
                Rng g(d.id);
                std::vector<V2> p{{.012f, y0}, {.02f, y0 + .012f}, {.0155f, y0 + .05f}, {.016f, .08f}, {.024f, lo * .55f}, {R * .8f, lo}, {R, lerpf(lo, hi, .35f)}, {R * 1.02f, lerpf(lo, hi, .75f)}, {R * .72f, hi + .01f}, {R * .3f, hi + .022f}};
                CpuMesh c = lathe(p, 9, SURF_WOOD, 35); warp(c, [&](V3 q) { float k = saturate((q.y - .1f) / hi); q.x += .012f * sinf(q.y * 9) * k; q.z += .009f * cosf(q.y * 7) * k; return q; }); add(c);
                for (int k = 0; k < 9; k++) { float a = k * 2.4f, y = lerpf(lo, hi - .01f, (k % 5) / 4.f); V3 o{sinf(a), 0, cosf(a)}; if (k % 3 == 0) add(ball({.017f, .012f, .017f}, 6, 4, SURF_WOOD, 95), o * (R * .85f) + V3{0, y, 0}); else add(cone(o * (R * .8f) + V3{0, y, 0}, o * (R * 1.35f) + V3{0, y + .004f, 0}, .0045f, 4, SURF_METAL)); }
                add(grip(y0 + .03f, .09f, .0165f)); return;
            }
            case MA_FLANGED: default: {
                add(shaft(y0, lo - .01f, r, d.id, SURF_METAL)); add(grip(y0 + .015f, .08f, r * 1.12f)); add(knob(y0, r * 1.7f, metal, 7)); add(discGuard(.09f, r * 1.7f, .004f, metal));
                float a = lo - .035f, b = hi + .03f; add(lathe({{r, a - .01f}, {r * 1.4f, a}, {r * 1.4f, b - .01f}, {r * .9f, b}, {0, b + .035f}}, 7, metal, 20));
                CpuMesh fl = extrude({{r, a}, {R * .72f, lo - .012f}, {R * 1.12f, lerpf(lo, hi, .42f)}, {R * 1.05f, lerpf(lo, hi, .62f)}, {R * .6f, hi + .005f}, {r, b - .006f}}, -.0042f, .0042f, .0022f, metal, 15, 140);
                for (int k = 0; k < 7; k++) add(fl, Xform{{}, quatYaw(2 * PI * k / 7)});
                return;
            }
            case MA_SPIKED: {
                add(shaft(y0, lo, r, d.id)); add(grip(y0 + .01f, .08f, r * 1.1f)); add(ferrule(lo - R - .07f, lo - R * .6f, r * 1.05f)); add(ferrule(y0 - .004f, y0 + .02f, r));
                add(ballHead(R, 2, d.id), {0, (lo + hi) * .5f, 0}); if (auto* t = top()) add(spike({0, hi + R * .5f, 0}, t->b, .015f, metal)); return;
            }
            case MA_HAMMER: {
                add(shaft(y0, hi - R * .5f, r * .95f, d.id, SURF_WOOD)); add(grip(y0 + .01f, .08f, r * 1.1f)); add(ferrule(y0 - .004f, y0 + .02f, r)); add(langets(lo - .2f, lo - .03f, r * .9f));
                warhead(z, r); return;
            }
            case MA_PAN: {
                float cy = (lo + hi) * .5f, rr = R * 1.04f;
                add(lathe({{rr * .78f, -.016f}, {rr * .84f, -.014f}, {rr * .98f, .02f}, {rr * 1.02f, .024f}, {rr * .97f, .024f}, {rr * .8f, -.008f}, {rr * .74f, -.0095f}}, 22, SURF_METAL, 28, 0, 1, 1, 80), Xform{{0, cy, 0}, QX});
                add(extrude({{-.012f, -.1f}, {-.017f, -.08f}, {-.012f, .02f}, {-.010f, cy - rr * .98f}, {.010f, cy - rr * .98f}, {.012f, .02f}, {.017f, -.08f}, {.012f, -.1f}}, -.006f, .006f, .003f, SURF_METAL, 25, 90), {0, 0, .004f});
                add(ringLoop({0, -.112f, .004f}, {0, 0, 1}, .012f, .004f, 10, SURF_METAL)); add(tube({{0, cy - rr * .72f, -.004f}, {0, cy - rr * .95f, .012f}, {0, cy - rr * 1.15f, .006f}}, {.010f, .012f, .009f}, 6, SURF_METAL, false, 50, 90)); return;
            }
            case MA_FISH: fish(lo, hi, R); return;
            case MA_ARM: limb(false); return;
        }
    }
    void warhead(const StrikeZone* z, float r) {   // hammer face at +X, beak at -X, optional top spike
        float y = z->a.y, R = z->radius, x1 = std::max(z->a.x, z->b.x) + R * .55f;
        add(hammerHead(-r * .9f, x1, y, R, metal, true)); add(box({r * 1.5f, R * .85f, r * 1.35f}, .004f, metal, 120), {0, y, 0});
        for (auto* p : P) if (fabsf(p->b.x - p->a.x) > fabsf(p->b.y - p->a.y)) {
            V3 a{0, p->a.y + .004f, 0}, b = p->b; auto c = bezier(a, {b.x * .4f, a.y + .018f, 0}, {b.x * .8f, a.y + .008f, 0}, b, 6);
            add(tube(c, {R * .8f, R * .74f, R * .64f, R * .52f, R * .38f, R * .2f, 0}, 4, metal, false, 15, 140));
        }
        if (auto* t = top()) add(spike({0, y + R * .5f, 0}, t->b, .014f, metal));
        else add(knob(y + R * .95f, r * .9f, metal, 6));
    }
    void hammer() {
        const StrikeZone* z = nullptr; for (auto* q : B) if (q->a.y > .05f) { z = q; break; }
        if (!z) { static const StrikeZone dz{Z_BLUNT, {-.08f, .9f, 0}, {.08f, .9f, 0}, {}, .05f, 0}; z = &dz; }
        float y = (z->a.y + z->b.y) * .5f, R = z->radius, r = .0175f, y0 = tail(), x0 = std::min(z->a.x, z->b.x), x1 = std::max(z->a.x, z->b.x);
        if (d.look == HA_LEG) { limb(true); return; }
        auto pole = [&](float y1) { add(shaft(y0, y1, r, d.id)); add(grip(-.09f, .09f, r * 1.08f)); add(upperGrip(r)); add(ferrule(y0 - .004f, y0 + .025f, r)); };
        switch (d.look) {
            case HA_BEAK: default: pole(y + R * .4f); add(langets(y - .34f, y - R - .02f, r * .9f)); warhead(z, r); break;
            case HA_MAUL: {
                pole(y + R + .012f);
                float hx = (x1 - x0) * .5f + R * .55f, cx = (x0 + x1) * .5f;
                add(box({hx, R * .97f, R * .97f}, .014f, metal, 112), {cx, y, 0});
                for (float s : {-1.f, 1.f}) add(box({.013f, R * 1.09f, R * 1.09f}, .006f, metal, 140), {cx + s * (hx - .045f), y, 0});
                add(wraps(y - R - .1f, y - R - .02f, r, 3)); break;
            }
            case HA_ANVIL: {
                pole(y - R * .3f);
                auto sec = [&](float x, float h0, float h1, float w) { float b = std::min(.008f, w * .3f); return Ring{{x, h0, w - b}, {x, h0 + b, w}, {x, h1 - b, w}, {x, h1, w - b}, {x, h1, -w + b}, {x, h1 - b, -w}, {x, h0 + b, -w}, {x, h0, -w + b}}; };
                float top1 = y + R * .95f, w = R * .8f; Soup s;
                s.loft({sec(x0 - .02f, top1 - .035f, top1, w * .8f), sec(x0 + .06f, top1 - .06f, top1, w), sec(x1 - .1f, top1 - .068f, top1, w), sec(x1 - .098f, top1 - .068f, top1 - .012f, w * .85f), sec(x1 - .05f, top1 - .055f, top1 - .012f, w * .62f), sec(x1, top1 - .04f, top1 - .012f, w * .36f), sec(x1 + .05f, top1 - .022f, top1 - .010f, w * .08f)}, metal, 118);
                add(s.done(18));
                float bx = (x0 + x1) * .5f - .02f, b0 = y - R * 1.02f; std::vector<Ring> rg;   // waist and foot
                for (auto [u, sx, sz] : {std::tuple{0.f, .105f, .072f}, {.16f, .105f, .072f}, {.3f, .085f, .055f}, {.55f, .055f, .04f}, {.8f, .065f, .05f}, {1.f, .085f, .06f}}) { float yy = lerpf(b0, top1 - .055f, u), q = .012f; rg.push_back({{bx + sx, yy, sz - q}, {bx + sx, yy, -sz + q}, {bx + sx - q, yy, -sz}, {bx - sx + q, yy, -sz}, {bx - sx, yy, -sz + q}, {bx - sx, yy, sz - q}, {bx - sx + q, yy, sz}, {bx + sx - q, yy, sz}}); }
                Soup f; f.loft(rg, metal, 105); add(f.done(18));
                add(ferrule(b0 - .05f, b0 + .004f, r * 1.4f)); add(box({.007f, .002f, .007f}, 0, SURF_LEATHER, 10), {x0 + .02f, top1 + .0012f, 0}); break;
            }
            case HA_SAINT: pole(y - R * .7f); add(stoneHead(R * 2.05f), {0, y, 0}); add(wraps(y - R * 1.5f, y - R * .9f, r * 1.15f, 3, SURF_METAL)); break;
            case HA_METEOR: {
                pole(y - R * .6f); Rng g(d.id * 31u);
                CpuMesh k = rock({R * 1.04f, R * .98f, R * 1.02f}, 9, g, .09f); tint(k, .4f); add(k, {0, y, 0});
                for (int j = 0; j < 10; j++) { V3 u = g.unit(), v = normalize(cross(u, g.unit())); std::vector<V3> p; for (int q = -2; q <= 2; q++) p.push_back(V3{0, y, 0} + normalize(u + v * (q * .22f) + g.unit() * .07f) * (R * .985f)); add(tube(p, {.002f, .011f, .015f, .011f, .002f}, 5, SURF_GLOW)); }
                for (int j = 0; j < 4; j++) { float a = j * PI / 2 + .5f; V3 o{sinf(a), 0, cosf(a)}; add(tube(bezier(V3{0, y - R * 1.35f, 0} + o * r, V3{0, y - R, 0} + o * (R * .8f), V3{0, y - R * .4f, 0} + o * (R * 1.15f), V3{0, y + R * .15f, 0} + o * (R * 1.02f), 6), {.008f, .009f, .009f, .008f, .007f, .006f, .003f}, 5, SURF_METAL, false, 50, 100)); }
                add(ferrule(y - R * 1.6f, y - R * 1.15f, r * 1.2f)); break;
            }
            case HA_BELL: {
                pole(y + R * .8f);
                CpuMesh bell = lathe({{R * 1.08f, -R * .95f}, {R * 1.1f, -R * .84f}, {R * .93f, -R * .6f}, {R * .78f, -R * .1f}, {R * .7f, R * .4f}, {R * .56f, R * .72f}, {R * .3f, R * .88f}, {r * .8f, R * .9f}, {r * .8f, R * .72f}, {R * .3f, R * .72f}, {R * .5f, R * .58f}, {R * .6f, R * .3f}, {R * .68f, -R * .15f}, {R * .84f, -R * .65f}, {R * .98f, -R * .93f}}, 20, SURF_GOLD, 24);
                tintBy(bell, [&](const Vtx& v) { V3 o{v.p.x, 0, v.p.z}; return dot(o, v.n) < 0 ? .45f : 1.f; }); add(bell, {0, y, 0});
                for (float q : {-.45f, .3f}) add(ringLoop({0, y + q * R, 0}, {0, 1, 0}, R * (q < 0 ? .88f : .725f), .006f, 20, SURF_GOLD));
                for (float q : {0.f, PI / 2}) add(moved(ringLoop({0, 0, 0}, {0, 0, 1}, R * .19f, .012f, 10, SURF_GOLD), {{0, y + R * 1.02f, 0}, quatYaw(q)}));
                add(ball({R * .2f, R * .2f, R * .2f}, 8, 6, SURF_METAL, 90), {R * .5f, y - R * .78f, 0}); add(tube({{r, y - R * .1f, 0}, {R * .32f, y - R * .4f, 0}, {R * .5f, y - R * .78f, 0}}, .008f, 5, SURF_METAL)); break;
            }
        }
    }
    void fish(float lo, float hi, float R) {
        // cod, held by the tail; head at the far end, back toward -X, belly toward +X
        std::vector<Ring> rg; float y0 = -.07f, y1 = std::max(d.length, hi + .08f);
        struct S { float u, w, h, o; };
        for (S s : {S{0, .016f, .024f, 0}, S{.1f, .017f, .026f, 0}, S{.22f, .025f, .04f, 0}, S{.38f, .044f, .068f, .006f}, S{.55f, .058f, .088f, .012f}, S{.7f, .06f, .092f, .012f}, S{.79f, .056f, .084f, .010f}, S{.82f, .054f, .08f, .008f}, S{.9f, .044f, .064f, .004f}, S{.96f, .03f, .042f, .004f}, S{1, .012f, .018f, .002f}}) {
            Ring g; float y = lerpf(y0, y1, s.u), k = R / .09f;
            for (int j = 0; j < 12; j++) { float a = 2 * PI * j / 12; g.push_back({(cosf(a) * s.h + s.o) * k, y, -sinf(a) * s.w * k * (.85f + .15f * fabsf(sinf(a)))}); }
            rg.push_back(g);
        }
        Soup s; s.loft(rg, SURF_LEATHER, 150); CpuMesh b = s.done(50);
        tintBy(b, [&](const Vtx& v) { return v.p.x > .03f ? 1.6f : v.p.x < -.03f ? .6f : 1.f; });
        add(b);
        auto fin = [&](std::vector<V2> p, float sh = 95) { add(extrude(p, -.0035f, .0035f, .0015f, SURF_LEATHER, 20, (uint8_t)sh)); };
        fin({{-.014f, y0 + .02f}, {-.09f, y0 - .075f}, {-.045f, y0 - .058f}, {0, y0 - .045f}, {.045f, y0 - .058f}, {.09f, y0 - .075f}, {.014f, y0 + .02f}});
        for (auto [a, c, h] : {std::tuple{.24f, .38f, .05f}, {.42f, .55f, .055f}, {.59f, .72f, .06f}}) { float ya = lerpf(y0, y1, a), yc = lerpf(y0, y1, c), x = -lerpf(.03f, .08f, (a - .2f) / .4f); fin({{x + .02f, ya}, {x - h * .7f, ya - .01f}, {x - h, lerpf(ya, yc, .55f)}, {x + .01f, yc}}); }
        for (auto [a, c] : {std::pair{.25f, .36f}, {.42f, .54f}}) { float ya = lerpf(y0, y1, a), yc = lerpf(y0, y1, c), x = lerpf(.03f, .085f, (a - .2f) / .25f); fin({{x - .02f, ya}, {x + .045f, ya - .01f}, {x + .05f, lerpf(ya, yc, .5f)}, {x - .01f, yc}}); }
        float yh = lerpf(y0, y1, .9f);
        for (float z : {-1.f, 1.f}) {
            add(ball({.014f, .014f, .008f}, 10, 6, SURF_BONE, 200), {-.02f, yh, z * .042f}); add(ball({.007f, .007f, .006f}, 8, 5, SURF_LEATHER, 5), {-.02f, yh, z * .0475f});
            float yg = lerpf(y0, y1, .81f); add(tube(bezier({-.05f, yg, z * .044f}, {-.02f, yg - .03f, z * .062f}, {.04f, yg - .03f, z * .06f}, {.075f, yg + .005f, z * .034f}, 6), {.002f, .004f, .005f, .005f, .005f, .004f, .002f}, 5, SURF_LEATHER, false, 50, 30));
            add(moved(extrude({{0, 0}, {.03f, -.085f}, {-.02f, -.095f}, {-.022f, -.01f}}, -.002f, .002f, .001f, SURF_LEATHER, 20, 90), {{.02f, yg - .03f, z * .058f}, quatAxis({1, 0, 0}, -z * .4f)}));
        }
        add(tube(bezier({.045f, y1 - .06f, .03f}, {.05f, y1 + .01f, .025f}, {.05f, y1 + .01f, -.025f}, {.045f, y1 - .06f, -.03f}, 8), .008f, 5, SURF_LEATHER, false, 60));   // open lower jaw
        add(tube({{.04f, y1 - .035f, 0}, {.065f, y1 - .05f, 0}}, {.004f, .0008f}, 5, SURF_LEATHER));   // chin barbel
        add(wraps(-.045f, .045f, .026f, 6)); (void)lo;
    }
    void limb(bool leg) {
        auto part = [&](std::initializer_list<Vector4> st, uint8_t surf, uint8_t sh = 128) {   // y, x offset, rx, rz
            std::vector<Ring> rg; for (auto& s : st) { Ring g; for (int j = 0; j < 12; j++) { float a = 2 * PI * j / 12; g.push_back({s.y + cosf(a) * s.z, s.x, -sinf(a) * s.w}); } rg.push_back(g); }
            Soup s; s.loft(rg, surf, sh); return s.done(50);
        };
        if (!leg) {   // stump in hand, open hand at the far end
            float L = d.length;
            add(part({{-.115f, 0, .012f, .012f}, {-.12f, 0, .036f, .034f}, {-.095f, 0, .044f, .042f}, {-.02f, 0, .047f, .044f}, {.07f, 0, .044f, .04f}, {.14f, .002f, .038f, .036f}, {.185f, .006f, .039f, .037f}, {.24f, .004f, .043f, .037f}, {.32f, .002f, .036f, .031f}, {L - .24f, 0, .027f, .021f}, {L - .2f, 0, .026f, .018f}, {L - .195f, 0, .01f, .01f}}, SURF_SKIN));
            add(lathe({{.010f, -.165f}, {.014f, -.158f}, {.0105f, -.14f}, {.0105f, -.1f}}, 7, SURF_BONE, 30));
            for (int k = 0; k < 5; k++) { float a = k * 1.3f; add(tube({{cosf(a) * .026f, -.11f, sinf(a) * .025f}, {cosf(a) * .033f, -.135f, sinf(a) * .03f}, {cosf(a) * .03f, -.15f - .008f * (k % 3), sinf(a) * .03f}}, {.007f, .006f, .001f}, 5, SURF_SKIN, false, 50, 60)); }
            add(part({{L - .205f, 0, .022f, .014f}, {L - .195f, 0, .029f, .0175f}, {L - .15f, 0, .043f, .019f}, {L - .115f, 0, .044f, .016f}, {L - .1f, 0, .036f, .011f}}, SURF_SKIN));
            for (int k = 0; k < 4; k++) { float x = -.032f + .0213f * k, l = k == 0 ? .066f : k == 1 ? .083f : k == 2 ? .09f : .08f, c = .020f + .004f * k; float fan = (k - 1.6f) * .012f; add(tube({{x, L - .11f, 0}, {x + fan * .5f, L - .11f + l * .5f, c * .35f}, {x + fan, L - .11f + l * .82f, c * .9f}, {x + fan, L - .108f + l, c * 1.3f}}, {.0098f, .0092f, .008f, .004f}, 6, SURF_SKIN)); }
            add(tube({{.032f, L - .18f, .004f}, {.062f, L - .15f, .014f}, {.078f, L - .115f, .02f}, {.08f, L - .095f, .022f}}, {.014f, .012f, .010f, .004f}, 6, SURF_SKIN)); return;
        }
        // leg: ankle in the hands, the thigh is the club head
        float L = d.length; auto* z = B[0]; float lo = z->a.y;
        add(part({{-.235f, 0, .02f, .02f}, {-.22f, 0, .036f, .032f}, {-.17f, 0, .034f, .029f}, {-.06f, 0, .037f, .034f}, {.06f, -.008f, .054f, .048f}, {.13f, -.012f, .058f, .052f}, {.2f, -.004f, .05f, .046f}, {.27f, .004f, .053f, .05f}, {lo, .004f, .056f, .052f}, {lerpf(lo, L, .35f), .002f, .068f, .066f}, {lerpf(lo, L, .75f), 0, .08f, .078f}, {L - .03f, 0, .082f, .08f}, {L - .015f, 0, .07f, .068f}, {L - .022f, 0, .02f, .02f}}, SURF_SKIN));
        add(lathe({{.017f, L - .06f}, {.016f, L + .025f}, {.022f, L + .045f}, {.009f, L + .05f}}, 8, SURF_BONE, 30));
        for (int k = 0; k < 6; k++) { float a = k * 1.05f; add(tube({{cosf(a) * .055f, L - .03f, sinf(a) * .055f}, {cosf(a) * .06f, L + .012f, sinf(a) * .058f}, {cosf(a) * .05f, L + .03f + .012f * (k % 2), sinf(a) * .05f}}, {.012f, .010f, .002f}, 5, SURF_SKIN, false, 50, 60)); }
        // foot points toward +X
        std::vector<Ring> rg; for (auto [x, h, w] : {std::tuple{-.045f, .02f, .02f}, {-.03f, .035f, .032f}, {.02f, .04f, .036f}, {.08f, .03f, .042f}, {.13f, .02f, .046f}, {.15f, .015f, .042f}}) { Ring g; for (int j = 0; j < 10; j++) { float a = 2 * PI * j / 10; g.push_back({x, -.262f + h + sinf(a) * h, cosf(a) * w}); } rg.push_back(g); }
        Soup f; f.loft(rg, SURF_SKIN, 128); add(f.done(50));
        for (int k = 0; k < 5; k++) add(ball({k ? .016f : .023f, k ? .010f : .014f, k ? .0085f : .012f}, 7, 5, SURF_SKIN), {.158f - k * .007f, -.247f, .03f - k * .0175f});
    }
    void flail() {
        float L = d.length * .55f, r = d.twoHanded ? .0175f : .0145f, y0 = tail();
        add(shaft(y0, L, r, d.id)); add(grip(d.twoHanded ? -.27f : y0 + .01f, .085f, r * 1.1f, d.look == FL_WOOD ? SURF_WOOD : SURF_LEATHER));
        if (d.look == FL_WOOD) { add(wraps(L - .06f, L - .005f, r, 3)); add(ringLoop({0, L + .012f, 0}, {0, 0, 1}, .014f, .004f, 8, SURF_LEATHER)); }
        else {
            add(ferrule(L - .07f, L, r)); add(ferrule(y0 - .004f, y0 + .02f, r)); add(ringLoop({0, L + .012f, 0}, {0, 0, 1}, .015f, .0042f, 10, SURF_METAL));
            for (int k = 0; k < 4; k++) { float a = k * PI / 2; add(ball({.004f, .004f, .004f}, 6, 4, SURF_METAL, 165), {sinf(a) * r * 1.12f, L - .035f, cosf(a) * r * 1.12f}); }
            if (d.look == FL_SPIKED) { add(knob(y0 - .01f, r * 1.7f, SURF_METAL, 6)); for (int k = 0; k < 4; k++) { float a = k * PI / 2 + PI / 4; add(cone({sinf(a) * r, L - .02f, cosf(a) * r}, {sinf(a) * r * 2.6f, L + .012f, cosf(a) * r * 2.6f}, .006f, 4, SURF_METAL)); } }
        }
    }
    void spear() {
        const StrikeZone* t = top(); float y1 = t ? t->b.y : d.length, r = .0155f, y0 = d.twoHanded ? -.75f : -.6f;
        const StrikeZone* e = E.empty() ? nullptr : E[0];
        if (d.look == SP_FORK || d.look == SP_TRIDENT) {
            bool tri = d.look == SP_TRIDENT; float by = 1e9f, w = .05f;
            for (auto* p : P) { by = std::min(by, p->a.y); w = std::max(w, fabsf(p->b.x)); }
            by -= .02f; add(shaft(y0, by - .02f, r, d.id)); add(ferrule(by - .14f, by, r)); if (!tri) add(wraps(by - .2f, by - .15f, r, 2));
            for (auto* p : P) {
                float x = p->b.x;
                if (fabsf(x) < .01f) { add(tube({{0, by - .06f, 0}, {0, by + .05f, 0}, {0, y1 - .06f, 0}, {0, y1, 0}}, {tri ? .010f : .008f, tri ? .010f : .007f, .006f, 0}, 6, metal)); }
                else { auto c = bezier({0, by - .03f, 0}, {x * 1.05f, by - .03f, 0}, {x * 1.15f, by + .02f, 0}, {x, by + .1f, 0}, 6); c.push_back({x, p->b.y - .05f, 0}); c.push_back({x, p->b.y, 0}); add(tube(c, {tri ? .010f : .008f, .0095f, .009f, .0085f, .008f, .0075f, .007f, .0055f, 0}, 6, metal)); }
                if (tri) { V3 q = p->b; for (float s : {-1.f, 1.f}) add(spike({q.x, q.y - .045f, 0}, {q.x + s * .024f, q.y - .082f, 0}, .006f, metal)); }
            }
            if (tri) { for (float s : {-1.f, 1.f}) add(tube(bezier({s * w, by + .02f, 0}, {s * (w + .04f), by - .01f, 0}, {s * (w + .035f), by - .06f, 0}, {s * (w + .005f), by - .05f, 0}, 6), {.007f, .007f, .006f, .005f, .004f, .003f, .001f}, 5, metal)); add(ball({.02f, .024f, .02f}, 8, 6, metal, 100), {0, by - .02f, 0}); }
        } else {
            float b0 = (e ? e->a.y : t->a.y) - .02f, hw = d.look == SP_WINGED ? .034f : .028f;
            Blade b; b.y0 = b0; b.y1 = y1; float mid = lerpf(b0, y1, .28f);
            b.xr = [=](float y) { return y < mid ? lerpf(.010f, hw, ss(b0, mid, y)) : hw * (1 - .1f * (y - mid) / (y1 - mid)); }; b.xl = [x = b.xr](float y) { return -x(y); };
            b.tipLen = y1 - mid - .02f; b.tipPow = 1.25f; b.n = 8; b.t0 = .008f; b.t1 = .004f; b.surf = metal; add(b.build());
            add(lathe({{r * 1.18f, b0 - .13f}, {r * 1.25f, b0 - .12f}, {r * .95f, b0 - .02f}, {r * .7f, b0 + .03f}, {r * .3f, b0 + .07f}}, 8, metal, 25, PI / 8)); add(shaft(y0, b0 - .02f, r, d.id));
            if (d.look == SP_WINGED) { CpuMesh w = extrude({{.0f, b0 - .09f}, {.05f, b0 - .075f}, {.085f, b0 - .035f}, {.05f, b0 - .045f}, {.0f, b0 - .045f}}, -.004f, .004f, .002f, metal, 15, 140); add(w); add(scaled(w, {-1, 1, 1})); }
            else for (float s : {-1.f, 1.f}) add(ball({.004f, .004f, .004f}, 6, 4, metal, 160), {0, b0 - .07f, s * r * 1.15f});
        }
        add(wraps(-.07f, .08f, r, 7)); if (d.twoHanded) add(upperGrip(r));
        add(lathe({{0, y0 - .05f}, {r * .9f, y0 + .01f}, {r * 1.1f, y0 + .03f}, {r * .9f, y0 + .04f}}, 8, SURF_METAL, 25, PI / 8));
    }
    void pole() {
        const StrikeZone* t = top(); const StrikeZone* e = E.empty() ? nullptr : E[0];
        float r = .0175f, y0 = -.6f, lo = e ? std::min(e->a.y, e->b.y) : d.length * .7f, hi = e ? std::max(e->a.y, e->b.y) : d.length, h = hi - lo, ex = e ? fabsf(e->a.x) : .15f;
        if (d.look == PO_GLAIVE) {
            Blade b; b.surf = metal; float g = lo - .05f, x0 = e->a.x, x1 = e->b.x; b.y0 = g; b.y1 = t ? t->b.y : hi + .05f; b.tipX = t ? t->b.x : x1; b.cutL = false; b.bev = .4f; b.t0 = .006f; b.t1 = .0035f; b.fw = .12f; b.fend = .7f; b.tipLen = .14f; b.tipPow = 2; b.n = 16;
            b.xr = [=](float y) { float u = (y - lo) / h; return y < lo ? lerpf(.014f, x0, ss(g, lo, y)) : x0 + (x1 - x0) * u + .010f * 4 * u * (1 - u); };
            b.xl = [=, x = b.xr](float y) { return y < lo ? lerpf(-.014f, x0 - .046f, ss(g, lo, y)) : x(y) - lerpf(.046f, .06f, saturate((y - lo) / h)); };
            add(b.build()); add(extrude({{-.012f, lo + h * .3f}, {-.075f, lo + h * .52f}, {-.03f, lo + h * .44f}, {.0f, lo + h * .55f}}, -.003f, .003f, .0012f, metal, 15, 140));
            add(lathe({{r * 1.15f, g - .14f}, {r * 1.25f, g - .13f}, {r * 1.05f, g}, {r * .5f, g + .04f}}, 8, metal, 25, PI / 8)); add(shaft(y0, g - .01f, r, d.id)); add(ringLoop({0, g - .02f, 0}, {0, 1, 0}, r * 1.2f, .005f, 10, SURF_GOLD));
            for (int k = 0; k < 5; k++) { float a = k * 1.256f; add(tube({{sinf(a) * r, g - .15f, cosf(a) * r}, {sinf(a) * r * 2.1f, g - .2f, cosf(a) * r * 2.1f}, {sinf(a) * r * 2.3f, g - .27f, cosf(a) * r * 2.3f}}, {.008f, .009f, .001f}, 5, SURF_CLOTH, false, 50, 80)); }
        } else if (d.look == PO_BARDICHE) {
            // long crescent: two mounts, belly free of the shaft
            std::vector<V3> in, out; int n = 16; Soup s;
            for (int k = 0; k <= n; k++) { float u = (float)k / n, w = 2 * u - 1; out.push_back({ex + .02f * (.4f - w * w), lerpf(lo, hi, u), 0}); in.push_back({out.back().x - .10f * (1 - powf(fabsf(w), 2.2f)) - .004f, lerpf(lo + .008f, hi - .012f, u), 0}); }
            std::vector<Ring> rg; for (int k = 0; k <= n; k++) { V3 a = in[k], b = out[k], c = lerp(a, b, .62f); float th = .0055f; rg.push_back({b, c + V3{0, 0, th}, a + V3{0, 0, th * .8f}, a - V3{0, 0, th * .8f}, c - V3{0, 0, th}}); }
            for (int k = 0; k < n; k++) for (int j = 0; j < 5; j++) s.quad(rg[k][j], rg[k][(j + 1) % 5], rg[k + 1][(j + 1) % 5], rg[k + 1][j], metal, j == 0 || j == 4 ? 162 : 122);
            s.cap(rg[0], true, metal); s.cap(rg[n], false, metal); add(s.done(12));
            float ym = lerpf(lo, hi, .5f); add(eyeSocket(ym - .055f, ym + .055f, r * 1.35f, metal)); add(box({(ex - .08f) * .5f, .03f, .009f}, .003f, metal, 118), {(ex - .08f) * .5f, ym, 0});
            add(tube(bezier({in[1].x + .02f, in[1].y + .01f, 0}, {.05f, lo + .01f, 0}, {.03f, lo - .01f, 0}, {.006f, lo - .02f, 0}, 5), {.007f, .009f, .009f, .009f, .009f, .009f}, 6, metal)); add(eyeSocket(lo - .05f, lo + .01f, r * 1.3f, metal));
            add(shaft(y0, lerpf(lo, hi, .72f), r, d.id));
        } else {
            add(axeBit(e->a, e->b, 1, r * .6f, lo + h * .24f, hi - h * .26f, .010f, 1.9f, 2.f, -.018f, metal));
            for (auto* p : P) if (p != t) { float y = p->a.y; add(extrude({{-r * .5f, y + h * .2f}, {p->b.x * .55f, y + .035f}, {p->b.x, p->b.y}, {p->b.x * .7f, y - .022f}, {p->b.x * .35f, y - .018f}, {-r * .5f, y - h * .17f}}, -.0048f, .0048f, .003f, metal, 15, 135)); }
            add(eyeSocket(lo - .02f, hi - h * .1f, r * 1.3f, metal)); add(langets(lo - .3f, lo - .02f, r * .9f)); add(shaft(y0, hi - h * .15f, r, d.id));
            if (t) { Blade b; b.surf = metal; b.y0 = hi - h * .12f; b.y1 = t->b.y; b.xl = taper(b.y0, b.y1, -.013f, -.010f); b.xr = taper(b.y0, b.y1, .013f, .010f); b.tipLen = (b.y1 - b.y0) * .8f; b.tipPow = 1.1f; b.n = 3; b.t0 = b.t1 = .008f; add(b.build()); add(discGuard(b.y0 + .004f, .021f, .007f, metal)); }
        }
        add(wraps(-.07f, .08f, r, 7)); add(upperGrip(r)); add(lathe({{0, y0 - .06f}, {r * .9f, y0 + .01f}, {r * 1.12f, y0 + .03f}, {r * .9f, y0 + .045f}}, 8, SURF_METAL, 25, PI / 8));
    }
    void scythe() {
        const StrikeZone* e = E[0]; const StrikeZone* t = P.empty() ? nullptr : P[0];
        bool death = d.look == 1; float r = .0175f, y0 = -.42f; V3 a = e->a, b = e->b, tp = t ? t->b : b + V3{.06f, -.03f, 0};
        float ty = std::max(a.y, b.y) + .05f;
        // shaft with a lazy S in the YZ plane... the grips sit at the hands
        auto c = spline({{0, y0, 0}, {-.012f, y0 * .5f, 0}, {0, 0, 0}, {.012f, ty * .45f, 0}, {-.01f, ty * .8f, 0}, {0, ty, 0}}, 4);
        add(tube(c, {r}, 8, SURF_WOOD)); if (death) for (float y : {.35f, .7f}) add(wraps(y, y + .06f, r * 1.1f, 2, SURF_METAL));
        // blade: lower edge on the zone line, bowed back above it
        std::vector<Ring> rg; int n = 18; V3 along = normalize(b - a), up = normalize(V3{-along.y, along.x, 0}); if (up.y < 0) up = up * -1.f;
        for (int k = 0; k <= n; k++) {
            float u = (float)k / n; V3 lo = u < .82f ? lerp(a, b, u / .82f) : lerp(b, tp, (u - .82f) / .18f);
            lo += up * ((death ? .030f : .022f) * sinf(std::min(1.f, u / .82f) * PI)) * .45f;
            float w = (death ? .085f : .06f) * powf(1 - u, .55f) + .0005f; if (k == n) w = 0;
            float th = .0055f * (1 - u * .7f); if (k == n) th = 0;
            V3 bk = lo + up * w; rg.push_back({lo, lerp(lo, bk, .35f) + V3{0, 0, th * .55f}, lerp(lo, bk, .82f) + V3{0, 0, th * .6f}, bk + V3{0, 0, th * 1.3f}, bk - V3{0, 0, th * 1.3f}, lerp(lo, bk, .82f) - V3{0, 0, th * .6f}, lerp(lo, bk, .35f) - V3{0, 0, th * .55f}});
            if (k == n) rg.back() = Ring(7, tp);
        }
        Soup s; const uint8_t col[7] = {165, 125, 100, 140, 100, 125, 165};
        for (int k = 0; k < n; k++) for (int j = 0; j < 7; j++) s.quad(rg[k][j], rg[k][(j + 1) % 7], rg[k + 1][(j + 1) % 7], rg[k + 1][j], metal, col[j]);
        s.cap(rg[0], true, metal); add(s.done(12));
        add(tube(bezier(a + up * .035f, a + up * .035f - along * .06f, V3{.02f, a.y, 0}, V3{.004f, a.y - .1f, 0}, 6), {.016f, .015f, .014f, .013f, .012f, .010f, .008f}, 6, metal)); add(eyeSocket(a.y - .09f, a.y + .02f, r * 1.4f, metal));
        if (death) { add(skull(.11f, 14), Xform{{-.02f, ty + .02f, .0f}, quatYaw(PI / 2)}); }
        else add(ferrule(ty - .02f, ty + .004f, r));
        add(wraps(-.06f, .06f, r, 5)); add(upperGrip(r));
        if (!death) add(tube({{0, .1f, 0}, {0, .1f, .07f}, {0, .115f, .13f}}, {.011f, .012f, .010f}, 7, SURF_WOOD));
    }
    void bow() {
        V3 T, Bn; bowNocks(d.id, T, Bn); float h = T.y, xn = T.x; bool war = d.look == BO_WAR, storm = d.look == BO_STORM, lng = d.look == BO_LONG;
        uint8_t surf = war || storm ? SURF_BONE : SURF_WOOD;
        for (float s : {1.f, -1.f}) {
            std::vector<V3> p = spline(lng ? std::vector<V3>{{0, 0, 0}, {.004f, .1f * s, 0}, {-.012f, h * .5f * s, 0}, {xn * .55f, h * .82f * s, 0}, {xn, h * s, 0}, {xn - .012f, (h + .03f) * s, 0}}
                                          : std::vector<V3>{{0, 0, 0}, {.012f, .08f * s, 0}, {.03f, h * .35f * s, 0}, {-.02f, h * .68f * s, 0}, {xn - .012f, h * .88f * s, 0}, {xn, h * s, 0}, {xn + .045f, (h + .045f) * s, 0}}, 3);
            std::vector<Ring> rg; size_t n = p.size();
            for (size_t k = 0; k < n; k++) {
                float u = (float)k / (n - 1); V3 t = normalize(p[std::min(k + 1, n - 1)] - p[k ? k - 1 : 0]), o = normalize(cross(t, {0, 0, 1})); float w = (lng ? .0165f : .021f) * (1 - .62f * u), th = (lng ? .015f : .0105f) * (1 - .45f * u); Ring g;
                for (int j = 0; j < 8; j++) { float a = 2 * PI * (j + .5f) / 8; g.push_back(p[k] + o * (cosf(a) * th) + V3{0, 0, sinf(a) * w}); } rg.push_back(g);
            }
            Soup q; q.loft(rg, surf, storm ? 150 : 128); add(q.done(35));
            add(ball({.009f, .010f, .009f}, 6, 5, SURF_BONE, 150), {xn, h * s, 0});
            if (war) { for (float u : {.3f, .55f}) add(wraps2(p[(size_t)(u * n)], .021f)); }
            if (storm) for (auto [u, l] : {std::pair{.3f, .11f}, {.48f, .14f}, {.66f, .10f}}) { V3 a = p[(size_t)(u * n)]; add(tube(bezier(a, a + V3{.05f, .01f * s, 0}, a + V3{.075f, l * .5f * s, 0}, a + V3{.06f, l * s, 0}, 5), {.012f, .010f, .008f, .006f, .004f, .0005f}, 6, SURF_BONE)); }
        }
        add(grip(-.06f, .06f, .019f)); add(box({.006f, .008f, .014f}, .002f, SURF_BONE, 150), {.012f, .066f, 0});
        if (storm) add(skull(.055f, 10), Xform{{.026f, -.09f, 0}, quatYaw(PI / 2)});
    }
    static CpuMesh wraps2(V3 p, float r) { return moved(lathe({{r * .8f, -.012f}, {r, -.006f}, {r, .006f}, {r * .8f, .012f}}, 8, SURF_LEATHER, 25, PI / 8, .75f, 1, 100), at(p)); }
    void crossbow() {
        // authored with the bolt flying toward +X, top side +Y, limbs +-Z; turned to +Y, +Z, +-X at the end
        bool siege = d.look == XB_SIEGE; float w = B.empty() ? .3f : fabsf(B[0]->b.x), px = B.empty() ? d.length * .8f : B[0]->a.y, k = siege ? 1.35f : 1.f, L = d.length;
        add(moved(extrude({{-.36f * k, -.1f}, {-.36f * k, .005f}, {-.2f * k, .012f}, {-.08f, .004f}, {.0f, .012f}, {L - .02f, .012f}, {L - .02f, -.03f}, {.12f, -.042f}, {.02f, -.036f}, {-.08f, -.045f}, {-.2f * k, -.06f}}, -.024f * k, .024f * k, .006f, SURF_WOOD, 25), at({0, .03f, 0})));
        CpuMesh gr = box({.33f * L, .0015f, .004f}, 0, SURF_LEATHER, 15); add(gr, {L * .55f, .0425f, 0});   // bolt groove
        for (float s : {-1.f, 1.f}) {
            auto p = spline({{px, .034f, 0}, {px + .005f, .034f, s * w * .3f}, {px - .025f, .034f, s * w * .68f}, {px - .1f, .034f, s * w * .97f}, {px - .105f, .034f, s * (w * .97f + .03f)}}, 3);
            std::vector<Ring> rg; size_t n = p.size(); for (size_t j = 0; j < n; j++) { float u = (float)j / (n - 1); V3 t = normalize(p[std::min(j + 1, n - 1)] - p[j ? j - 1 : 0]), o = normalize(cross(t, {0, 1, 0})); float a = .009f * k * (1 - .5f * u), b = .021f * k * (1 - .5f * u); rg.push_back({p[j] + o * a + V3{0, b, 0}, p[j] - o * a + V3{0, b, 0}, p[j] - o * a - V3{0, b, 0}, p[j] + o * a - V3{0, b, 0}}); }
            Soup q; q.loft(rg, SURF_METAL, 125); add(q.done(20)); add(box({.03f * k, .028f * k, .006f}, .002f, SURF_METAL, 110), {px - .005f, .033f, s * .029f * k});
        }
        add(cyl(.015f * k, -.02f, .02f, 10, SURF_BONE, .003f, 150), Xform{{.06f, .042f, 0}, QX});   // nut
        add(tube(bezier({.02f, -.005f, 0}, {.0f, -.055f, 0}, {-.08f, -.055f, 0}, {-.2f, -.075f, 0}, 7), {.006f}, 5, SURF_METAL));   // tickler
        std::vector<V3> st; for (V3 q : {V3{L - .02f, .055f, -.014f}, V3{L + .075f, .055f, -.034f}, V3{L + .11f, .02f, -.034f}, V3{L + .11f, .02f, .034f}, V3{L + .075f, .055f, .034f}, V3{L - .02f, .055f, .014f}}) st.push_back(q);
        add(tube(st, .006f, 6, SURF_METAL)); if (siege) { add(cyl(.03f, -.06f, .06f, 10, SURF_WOOD, .006f), Xform{{-.3f, .06f, 0}, QX}); for (float s : {-1.f, 1.f}) { add(tube({{-.3f, .06f, s * .06f}, {-.3f, .06f, s * .085f}, {-.3f, .13f, s * .09f}, {-.3f, .13f, s * .14f}}, .008f, 6, SURF_METAL)); add(box({.12f, .03f, .003f}, .001f, SURF_METAL, 135), {.25f, .015f, s * .034f}); } }
        m = moved(m, at({}, Quaternion{.5f, .5f, .5f, .5f}));
    }
    void shield() {
        // face toward +Z
        float w = .3f, h = .3f; for (auto* z : B) { w = std::max(fabsf(z->a.x), fabsf(z->b.x)) > .01f ? std::max(fabsf(z->a.x), fabsf(z->b.x)) : w; h = std::max(fabsf(z->a.y), fabsf(z->b.y)) > .01f ? std::max(fabsf(z->a.y), fabsf(z->b.y)) : h; }
        w += .012f; h += .012f; CpuMesh s; float zf = .045f;
        auto put = [&](const CpuMesh& o, V3 p) { s.append(o, at(p)); };
        auto rivets = [&](int n, float rr) { for (int k = 0; k < n; k++) { float a = 2 * PI * k / n; put(ball({.008f, .008f, .006f}, 6, 4, SURF_METAL, 165), {sinf(a) * rr, cosf(a) * rr, zf + .012f}); } };
        switch (d.look) {
            case SH_BUCKLER: {
                CpuMesh c = lathe({{w * .98f, -.02f}, {w, -.012f}, {w * .93f, 0}, {w * .5f, .012f}, {w * .44f, .02f}, {w * .34f, .045f}, {w * .16f, .058f}, {0, .06f}, {0, .052f}, {w * .3f, .04f}, {w * .42f, .008f}, {w * .9f, -.008f}}, 24, SURF_METAL, 24);
                s.append(c, {{0, 0, zf}, QX}); for (int k = 0; k < 8; k++) { float a = k * PI / 4; s.append(tube({{sinf(a) * w * .5f, cosf(a) * w * .5f, zf + .014f}, {sinf(a) * w * .93f, cosf(a) * w * .93f, zf + .003f}}, .005f, 5, SURF_METAL)); } break;
            }
            case SH_LID: {
                CpuMesh c = lathe({{w, -.012f}, {w * 1.02f, -.004f}, {w * .97f, .004f}, {w * .7f, .024f}, {w * .3f, .036f}, {0, .038f}, {0, .031f}, {w * .3f, .029f}, {w * .7f, .017f}, {w * .95f, -.004f}}, 26, SURF_METAL, 24, 0, 1, 1, 92); s.append(c, {{0, 0, zf}, QX});
                s.append(ringLoop({0, 0, zf + .03f}, {0, 0, 1}, w * .55f, .004f, 24, SURF_METAL)); s.append(tube(bezier({-.045f, 0, zf + .033f}, {-.045f, 0, zf + .085f}, {.045f, 0, zf + .085f}, {.045f, 0, zf + .033f}, 8), .0085f, 6, SURF_WOOD)); break;
            }
            case SH_ROUND: {
                int n = 7;
                for (int k = 0; k < n; k++) {   // planks, each a slice of the disc
                    float a = -w + 2 * w * k / n + .0012f, b = -w + 2 * w * (k + 1) / n - .0012f; std::vector<V2> p; auto Y = [&](float x) { return sqrtf(std::max(1e-5f, w * w * .985f - x * x)); };
                    for (int j = 0; j <= 4; j++) { float x = lerpf(a, b, j / 4.f); p.push_back({x, -Y(x)}); } for (int j = 4; j >= 0; j--) { float x = lerpf(a, b, j / 4.f); p.push_back({x, Y(x)}); }
                    CpuMesh q = extrude(p, zf, zf + .012f, .002f, SURF_WOOD, 25, (uint8_t)(k & 1 ? 118 : 140)); s.append(q);
                }
                s.append(ringLoop({0, 0, zf + .006f}, {0, 0, 1}, w, .0115f, 32, SURF_LEATHER)); rivets(12, w * .93f);
                s.append(lathe({{.098f, 0}, {.1f, .006f}, {.078f, .01f}, {.072f, .03f}, {.05f, .058f}, {.02f, .07f}, {0, .072f}}, 16, SURF_METAL, 24), {{0, 0, zf + .006f}, QX});
                for (int k = 0; k < 4; k++) { float a = k * PI / 2 + PI / 4; s.append(moved(extrude({{-.018f, .1f}, {-.03f, w * .5f}, {0, w * .88f}, {.03f, w * .5f}, {.018f, .1f}}, zf + .011f, zf + .0155f, .0015f, SURF_METAL, 15, 100), at({}, quatAxis({0, 0, 1}, a)))); }
                break;
            }
            case SH_KITE: case SH_TOWER: default: {
                bool kite = d.look != SH_TOWER; std::vector<V2> p;
                if (kite) { for (int k = 0; k <= 10; k++) { float a = PI * k / 10; p.push_back({cosf(a) * w, h - w * .85f + sinf(a) * w * .85f}); } for (int k = 1; k <= 7; k++) { float u = k / 8.f; p.push_back({-w * (1 - powf(u, 1.7f)), lerpf(h - w * .85f, -h, u)}); } p.push_back({0, -h}); for (int k = 7; k >= 1; k--) { float u = k / 8.f; p.push_back({w * (1 - powf(u, 1.7f)), lerpf(h - w * .85f, -h, u)}); } }
                else for (int c = 0; c < 4; c++) { static const float sx[4] = {1, -1, -1, 1}, sy[4] = {1, 1, -1, -1}; for (int k = 0; k <= 5; k++) { float u = k / 6.f; int n = (c + 1) & 3; if (c & 1) p.push_back({sx[c] * w, lerpf(sy[c] * h, sy[n] * h, u)}); else p.push_back({lerpf(sx[c] * w, sx[n] * w, u), sy[c] * h}); } }
                float curve = kite ? .75f : 1.15f; auto bend = [&](CpuMesh c) { warp(c, [&](V3 q) { q.z -= q.x * q.x * curve; return q; }); return c; };
                // slice into vertical strips so that the curvature is real geometry
                int n = 6; for (int k = 0; k < n; k++) {
                    float a = -w + 2 * w * k / n, b = a + 2 * w / n; std::vector<V2> c; auto clip = [](const std::vector<V2>& in, float x, float sg) { std::vector<V2> o; for (size_t i = 0; i < in.size(); i++) { V2 u = in[i], v = in[(i + 1) % in.size()]; float du = (u.x - x) * sg, dv = (v.x - x) * sg; if (du >= 0) o.push_back(u); if ((du > 1e-7f && dv < -1e-7f) || (du < -1e-7f && dv > 1e-7f)) o.push_back({x, u.y + (v.y - u.y) * du / (du - dv)}); } return o; };
                    c = clip(clip(p, a + .0008f, 1), b - .0008f, -1); std::vector<V2> cc; for (auto& q : c) if (cc.empty() || Vector2Distance(cc.back(), q) > 1e-4f) cc.push_back(q); while (cc.size() > 1 && Vector2Distance(cc.back(), cc[0]) < 1e-4f) cc.pop_back(); if (cc.size() < 3) continue;
                    s.append(bend(extrude(cc, zf, zf + .013f, .0015f, SURF_WOOD, 25, (uint8_t)(k & 1 ? 120 : 138))));
                }
                std::vector<V3> rim; for (auto& q : p) rim.push_back({q.x, q.y, zf + .006f - q.x * q.x * curve}); s.append(tube(rim, .011f, 6, SURF_METAL, true));
                CpuMesh em;
                if (kite) { em.append(extrude({{-.02f, h * .9f}, {-.02f, -h * .75f}, {0, -h * .88f}, {.02f, -h * .75f}, {.02f, h * .9f}}, zf + .012f, zf + .018f, .002f, SURF_METAL, 15, 100)); for (float q : {-1.f, 1.f}) em.append(extrude({{q * .02f, h * .3f}, {q * w * .5f, h * .34f}, {q * w * .85f, h * .42f}, {q * w * .5f, h * .22f}, {q * .02f, h * .2f}}, zf + .012f, zf + .018f, .002f, SURF_METAL, 15, 100)); em.append(lathe({{.07f, 0}, {.06f, .012f}, {.035f, .035f}, {0, .044f}}, 12, SURF_METAL, 24), {{0, h * .26f, zf + .01f}, QX}); }
                else {
                    for (float y : {-.72f, 0.f, .72f}) for (int k = 0; k < 4; k++) { float a = -w + w * .5f * k; em.append(box({w * .249f, .018f, .004f}, .001f, SURF_METAL, 105), {{a + w * .25f, y * h, zf + .014f}, {0, 0, 0, 1}}); }
                    em.append(lathe({{.085f, 0}, {.075f, .014f}, {.05f, .045f}, {0, .056f}}, 12, SURF_METAL, 24), {{0, 0, zf + .012f}, QX}); em.append(cone({0, 0, zf + .06f}, {0, 0, zf + .12f}, .014f, 6, SURF_METAL));
                }
                s.append(bend(em)); break;
            }
        }
        // hand grip across the back at the origin, arm straps
        s.append(moved(tube({{0, -.075f, zf}, {0, -.062f, .012f}, {0, -.04f, 0}, {0, .04f, 0}, {0, .062f, .012f}, {0, .075f, zf}}, {.009f, .011f, .0125f, .0125f, .011f, .009f}, 7, SURF_LEATHER), at({})));
        m.append(s);
    }
    void thrown() {
        if (d.look == TH_KNIFE) {
            float e0 = E.empty() ? .06f : E[0]->a.y; Blade b; b.y0 = e0 - .012f; b.y1 = d.length; b.xl = [=](float y) { return -.015f - .004f * sinf((y - e0) * 16); }; b.xr = [x = b.xl](float y) { return -x(y); }; b.tipLen = .1f; b.tipPow = 1.3f; b.n = 6; add(b.build());
            add(box({.0085f, (e0 + .06f) * .5f, .003f}, .0015f, SURF_METAL, 110), {0, (e0 - .06f) * .5f, 0}); add(ringLoop({0, -.075f, 0}, {0, 0, 1}, .014f, .0038f, 12, SURF_METAL)); add(wraps(-.045f, e0 - .015f, .0085f, 6));
        } else if (d.look == TH_AXE) { axe(); }
        else { float y1 = d.length, r = .0115f; Blade b; b.y0 = y1 - .2f; b.y1 = y1; b.xr = [=](float y) { return .007f + .011f * ss(y1 - .13f, y1 - .1f, y); }; b.xl = [x = b.xr](float y) { return -x(y); }; b.tipLen = .1f; b.tipPow = 1; b.n = 8; b.t0 = b.t1 = .0065f; add(b.build()); add(shaft(-.55f, y1 - .17f, r, d.id)); add(ferrule(y1 - .26f, y1 - .17f, r)); add(wraps(-.05f, .05f, r, 6)); add(cone({0, -.54f, 0}, {0, -.6f, 0}, r, 6, SURF_METAL)); }
    }
};
}  // namespace

bool bowNocks(uint16_t id, Vector3& top, Vector3& bottom) {
    const WeaponDef& d = weaponDef(id);
    if (d.cls == WC_BOW) {
        float h = .4f, x = d.look == BO_LONG ? -.13f : -.115f;
        for (auto& z : d.zones) if (z.type == Z_BLUNT) h = std::max(fabsf(z.a.y), fabsf(z.b.y));
        top = {x, h, 0}; bottom = {x, -h, 0};
        return true;
    }
    if (d.cls == WC_CROSSBOW) {
        float w = .3f, px = d.length * .8f;
        for (auto& z : d.zones) if (z.type == Z_BLUNT) { w = fabsf(z.b.x); px = z.a.y; }
        top = {w * .97f + .01f, px - .105f, .045f}; bottom = {-w * .97f - .01f, px - .105f, .045f};
        return true;
    }
    return false;
}

CpuMesh buildWeaponMesh(uint16_t id) {
    const WeaponDef& d = weaponDef(id);
    Maker k(d);
    switch (d.cls) {
        case WC_FIST: k.add(box({.018f, .03f, .012f}, .006f, SURF_LEATHER), {0, .01f, 0}); break;
        case WC_DAGGER: k.dagger(); break;
        case WC_SWORD1H: case WC_SWORD2H: k.sword(); break;
        case WC_AXE1H: case WC_AXE2H: k.axe(); break;
        case WC_MACE1H: k.mace(); break;
        case WC_HAMMER2H: k.hammer(); break;
        case WC_FLAIL: k.flail(); break;
        case WC_SPEAR: k.spear(); break;
        case WC_POLEARM: k.pole(); break;
        case WC_SCYTHE: k.scythe(); break;
        case WC_BOW: k.bow(); break;
        case WC_CROSSBOW: k.crossbow(); break;
        case WC_SHIELD: k.shield(); break;
        case WC_THROWN: k.thrown(); break;
        default: k.add(box({.02f, d.length * .5f, .02f}, .004f, metalOf(d)), {0, d.length * .5f, 0}); break;
    }
    return std::move(k.m);
}

CpuMesh buildFlailBall(uint16_t id) {
    const WeaponDef& d = weaponDef(id);
    float r = .055f; for (auto& z : d.zones) if (z.type == Z_BLUNT) { r = z.radius; break; }
    if (d.look == FL_WOOD) {   // swingle: a short club, chain joins at the -Y end
        CpuMesh m = lathe({{.012f, -r * 2.4f}, {r * .55f, -r * 2.2f}, {r * .62f, -r}, {r * .8f, r * .6f}, {r * .85f, r * 2}, {r * .5f, r * 2.4f}}, 8, SURF_WOOD, 35);
        m.append(ferrule(-r * 2.3f, -r * 1.7f, r * .62f)); m.append(ferrule(r * 1.1f, r * 1.7f, r * .84f));
        return m;
    }
    CpuMesh m = ballHead(r, d.look == FL_SPIKED ? 2 : 1, id);
    m.append(ringLoop({0, -r * 1.05f, 0}, {0, 0, 1}, r * .22f, r * .07f, 8, SURF_METAL));
    return m;
}

CpuMesh buildProjectileMesh(uint16_t id) {   // +Y = flight, origin at the tip
    const WeaponDef& d = weaponDef(id);
    CpuMesh m;
    auto fletch = [&](float y0, float y1, float w, int n, uint8_t surf) {
        CpuMesh f = extrude({{.002f, y0}, {w, y0 - .012f}, {w * .92f, lerpf(y0, y1, .45f)}, {.002f, y1}}, -.0009f, .0009f, 0, surf, 20, 150);
        for (int k = 0; k < n; k++) m.append(f, {{}, quatYaw(2 * PI * k / n + .3f)});
    };
    if (d.cls == WC_THROWN) {   // the weapon itself, tip at the origin
        float top = d.length; if (d.look == TH_AXE) for (auto& z : d.zones) top = std::max(top, z.b.y);
        return moved(buildWeaponMesh(id), at({0, -top, 0}));
    }
    if (d.cls == WC_CROSSBOW) {
        float k = d.look == XB_SIEGE ? 1.5f : 1.f, L = .38f * k, r = .0065f * k;
        m.append(lathe({{r * .8f, -L}, {r, -L + .01f}, {r * 1.1f, -L * .4f}, {r * .85f, -.05f * k}}, 7, SURF_WOOD, 40));
        m.append(spike({0, -.07f * k, 0}, {0, 0, 0}, .0115f * k, SURF_METAL)); m.append(ferrule(-.09f * k, -.055f * k, r)); fletch(-L + .02f, -L + .12f * k, .02f * k, 3, SURF_LEATHER);
        return m;
    }
    bool war = d.look == BO_WAR, storm = d.look == BO_STORM; float L = d.look == BO_SHORT ? .66f : .76f, r = war ? .0055f : .0046f;
    m.append(lathe({{r * .9f, -L}, {r * 1.15f, -L + .008f}, {r, -L + .02f}, {r, -.05f}}, 7, SURF_WOOD, 40));
    if (war || storm) { m.append(extrude({{0, 0}, {.011f, -.045f}, {.013f, -.062f}, {.004f, -.048f}, {.004f, -.07f}, {-.004f, -.07f}, {-.004f, -.048f}, {-.013f, -.062f}, {-.011f, -.045f}}, -.0022f, .0022f, .0012f, SURF_METAL, 12, 145)); m.append(ferrule(-.085f, -.055f, r)); if (storm) m.append(tube({{0, -.07f, 0}, {.003f, -.12f, .002f}, {-.002f, -.17f, 0}}, {.006f, .0065f, .003f}, 5, SURF_GLOW)); }
    else { Blade b; b.y0 = -.055f; b.y1 = 0; b.xl = [](float) { return -.0085f; }; b.xr = [](float) { return .0085f; }; b.tipLen = .045f; b.tipPow = 1.2f; b.n = 1; b.t0 = b.t1 = .0032f; m.append(b.build()); m.append(ferrule(-.07f, -.048f, r)); }
    fletch(-L + .02f, -L + .14f, .019f, 3, SURF_CLOTH);
    return m;
}
