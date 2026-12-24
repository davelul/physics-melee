#include "world/kit.h"
#include <tuple>

namespace mk {
static float ss(float a, float b, float x) { float t = saturate((x - a) / (b - a)); return t * t * (3 - 2 * t); }
static float lf(float a, float b, float t) { return a + (b - a) * t; }

// Assembled from crisp parts rather than one displaced sphere: sockets, cheekbones and teeth must survive as ink shapes.
CpuMesh skull(float size, int det, bool jaw) {
    if (det < 5) {   // wall filler, ~110 triangles
        CpuMesh t = moved(ball({.40f, .40f, .47f}, 6, 4, SURF_BONE, 150), at({0, .17f, -.08f})); Soup f; auto q = [](float y, float w, float z) { return Ring{{-w, y, 0}, {w, y, 0}, {w, y, z}, {-w, y, z}}; };
        f.loft({q(-.42f, .15f, .37f), q(-.08f, .27f, .39f), q(.2f, .28f, .36f)}, SURF_BONE, 145); t.append(f.done(20));
        for (float s : {-1.f, 1.f}) t.append(ball({.12f, .105f, .07f}, 5, 3, SURF_BONE, 3), at({s * .145f, .035f, .36f}));
        t.append(extrude({{-.052f, -.15f}, {.052f, -.15f}, {0, .0f}}, .3f, .405f, 0, SURF_BONE, 20, 3)); t.append(box({.13f, .014f, .02f}, 0, SURF_BONE, 5), at({0, -.31f, .365f}));
        return scaled(moved(t, at({0, .02f, 0})), V3{1, 1, 1} * size);
    }
    CpuMesh m; bool low = det < 8; int seg = std::max(7, det), rg = std::max(5, det / 2 + 1);
    CpuMesh c = ball({.385f, .40f, .47f}, seg, rg, SURF_BONE, 150);
    for (auto& v : c.v) if (v.p.z < 0) v.p.x *= 1 + .12f * saturate(-v.p.z * 2);
    m.append(c, at({0, .17f, -.08f}));
    auto sec = [](float y, float w, float z0, float z1, float b) { return Ring{{-w, y, z0}, {w, y, z0}, {w, y, z1 - b}, {w - b, y, z1}, {-w + b, y, z1}, {-w, y, z1 - b}}; };
    Soup f; f.loft({sec(-.36f, .15f, .0f, .36f, .09f), sec(-.26f, .19f, -.02f, .39f, .08f), sec(-.12f, .25f, -.05f, .38f, .10f), sec(.0f, .29f, -.05f, .36f, .09f), sec(.16f, .31f, -.05f, .385f, .12f), sec(.24f, .28f, -.05f, .33f, .12f)}, SURF_BONE, 145);
    m.append(f.done(30));
    for (float s : {-1.f, 1.f}) {
        m.append(moved(ball({.118f, .098f, .07f}, low ? 6 : 8, low ? 4 : 5, SURF_BONE, 3), {{s * .148f, .035f, .335f}, QuaternionMultiply(quatAxis({0, 1, 0}, s * .28f), quatAxis({0, 0, 1}, -s * .25f))}));      // socket
        if (!low) m.append(tube({{s * .10f, .145f, .37f}, {s * .20f, .15f, .345f}, {s * .30f, .06f, .25f}}, {.03f, .042f, .03f}, 5, SURF_BONE, false, 40, 170));                                  // brow
        m.append(tube({{s * .13f, -.12f, .385f}, {s * .26f, -.10f, .30f}, {s * .345f, -.02f, .10f}, {s * .33f, .0f, -.08f}}, {.03f, .05f, .036f, .02f}, low ? 3 : 5, SURF_BONE, false, 40, 165));     // cheekbone
    }
    m.append(extrude({{-.052f, -.14f}, {-.012f, -.115f}, {.012f, -.115f}, {.052f, -.14f}, {0, .0f}}, .3f, .398f, 0, SURF_BONE, 20, 3));
    if (low) { m.append(box({.14f, .03f, .03f}, 0, SURF_BONE, 185), at({0, -.385f, .335f})); m.append(box({.12f, .02f, .03f}, 0, SURF_BONE, 5), at({0, -.43f, .32f})); }
    else for (int k = 0; k < 6; k++) { float x = (k - 2.5f) * .05f; m.append(moved(box({.021f, .045f, .02f}, det > 11 ? .008f : 0.f, SURF_BONE, 185), at({x, -.385f, .355f - x * x * 1.6f}))); }
    if (jaw) {
        for (float s : {-1.f, 1.f}) m.append(tube({{s * .27f, -.06f, -.03f}, {s * .265f, -.34f, .02f}, {s * .20f, -.50f, .22f}, {s * .0f, -.56f, .34f}}, {.03f, .055f, .062f, .075f}, low ? 4 : 6, SURF_BONE, false, 40, 140));
        if (!low) for (int k = 0; k < 6; k++) { float x = (k - 2.5f) * .047f; m.append(moved(box({.019f, .04f, .018f}, det > 11 ? .008f : 0.f, SURF_BONE, 180), at({x, -.475f, .335f - x * x * 1.6f}))); }
    }
    return scaled(moved(m, at({0, jaw ? .03f : -.07f, 0})), V3{1, 1, 1} * (size * (jaw ? .82f : 1.f)));
}

CpuMesh stoneHead(float size) {
    CpuMesh m; const uint8_t S = SURF_STONE;
    m.append(ball({.34f, .42f, .37f}, 16, 11, S, 132), at({0, .08f, -.02f}));
    // beard: a grooved wedge
    std::vector<Ring> b; for (Vector4 q : {Vector4{-.56f, .06f, .05f, .26f}, Vector4{-.46f, .18f, .13f, .20f}, Vector4{-.30f, .285f, .22f, .13f}, Vector4{-.12f, .33f, .27f, .08f}, Vector4{-.02f, .30f, .25f, .06f}}) {
        Ring r; for (int j = 0; j < 24; j++) { float a = 2 * PI * j / 24, k = j & 1 ? .86f : 1.05f; r.push_back({sinf(a) * q.y * k, q.x + (j & 1 ? .02f : 0.f), cosf(a) * q.z * k + q.w}); } b.push_back(r); }
    Soup s; s.loft(b, S, 118); m.append(s.done(16));
    m.append(moved(extrude({{0, .13f}, {.045f, .10f}, {.045f, -.0f}, {.10f, -.12f}, {0, -.13f}}, -.045f, .045f, .02f, S, 20, 165), {{0, .06f, .32f}, quatAxis({0, 1, 0}, -PI / 2)}));   // nose, profile seen from the side
    for (float q : {-1.f, 1.f}) {
        m.append(moved(ball({.082f, .05f, .045f}, 10, 6, S, 175), {{q * .135f, .10f, .305f}, quatAxis({0, 1, 0}, q * .35f)}));
        m.append(moved(ball({.026f, .03f, .02f}, 6, 5, S, 10), {{q * .138f, .10f, .345f}, quatAxis({0, 1, 0}, q * .35f)}));
        m.append(tube({{q * .035f, .165f, .355f}, {q * .13f, .205f, .345f}, {q * .25f, .16f, .245f}}, {.028f, .04f, .022f}, 6, S, false, 40, 160));
        m.append(tube(bezier({q * .01f, -.115f, .37f}, {q * .08f, -.10f, .40f}, {q * .17f, -.15f, .36f}, {q * .22f, -.27f, .30f}, 5), {.03f, .038f, .036f, .028f, .018f, .005f}, 6, S, false, 40, 155));   // moustache
        m.append(ball({.03f, .075f, .05f}, 6, 5, S, 140), at({q * .335f, .06f, -.02f}));
    }
    m.append(box({.075f, .012f, .03f}, .004f, S, 15), at({0, -.175f, .345f}));
    m.append(lathe({{.355f, .24f}, {.385f, .26f}, {.385f, .34f}, {.365f, .37f}, {.29f, .37f}, {.29f, .24f}}, 16, S, 25, 0, 1, 1.05f, 150));
    for (int k = 0; k < 8; k++) { float a = 2 * PI * k / 8; m.append(moved(extrude({{-.075f, 0}, {.075f, 0}, {.035f, .09f}, {0, .19f}, {-.035f, .09f}}, -.025f, .025f, .01f, S, 20, 155), {{sinf(a) * .355f, .355f, cosf(a) * .37f}, quatYaw(a)})); }
    return scaled(m, V3{1, 1, 1} * (size * .9f));
}

// Robe: vertical folds as a ring modulation, deepest at the hem.
static CpuMesh robe(const std::vector<Vector4>& st, int seg, int folds, float amp, uint32_t seed, uint8_t surf, bool dark = true) {   // y, rx, rz, z offset
    Rng r(seed); float ph = r.range(0, 6);
    std::vector<Ring> rg; float y1 = st.back().x;
    for (auto& s : st) { Ring g; float k = 1 - s.x / std::max(.01f, y1); for (int j = 0; j < seg; j++) { float a = 2 * PI * j / seg, f = 1 + amp * k * cosf(a * folds + ph + s.x * 2); g.push_back({sinf(a) * s.y * f, s.x, cosf(a) * s.z * f + s.w}); } rg.push_back(g); }
    Soup s; s.loft(rg, surf); CpuMesh m = s.done(38);
    if (dark) tintBy(m, [&](const Vtx& v) { float a = atan2f(v.p.x, v.p.z), k = 1 - v.p.y / y1; return 1 + .35f * k * cosf(a * folds + ph + v.p.y * 2); });
    return m;
}

CpuMesh statue(int kind, float h, bool headless, uint32_t seed) {
    CpuMesh m, p; float f = h / 2.f;
    p.append(box({.42f, .16f, .42f}, .04f, SURF_STONE, 118), at({0, .16f, 0})); p.append(box({.34f, .3f, .34f}, .03f, SURF_STONE, 130), at({0, .6f, 0})); p.append(box({.4f, .07f, .4f}, .03f, SURF_STONE, 140), at({0, .95f, 0}));
    CpuMesh b = robe({{0, .34f, .30f, 0}, {.12f, .33f, .28f, 0}, {.6f, .25f, .21f, 0}, {.95f, .20f, .16f, .01f}, {1.15f, .23f, .17f, .01f}, {1.38f, .27f, .17f, -.01f}, {1.5f, .20f, .14f, -.01f}, {1.56f, .09f, .09f, 0}}, 24, 8, .13f, seed, SURF_STONE);
    if (kind == 1) for (float s : {-1.f, 1.f}) b.append(ball({.12f, .10f, .13f}, 8, 6, SURF_STONE, 140), at({s * .27f, 1.42f, -.01f}));
    // arms meeting in front
    float hy = kind == 0 ? 1.28f : 1.02f, hz = kind == 0 ? .28f : .30f;
    for (float s : {-1.f, 1.f}) b.append(tube(bezier({s * .25f, 1.42f, 0}, {s * .36f, 1.2f, .02f}, {s * .30f, 1.0f, .16f}, {s * .05f, hy - .05f, hz - .03f}, 6), {.09f, .10f, .105f, .10f, .095f, .085f, .07f}, 8, SURF_STONE));
    if (kind == 0) for (float s : {-1.f, 1.f}) b.append(box({.018f, .09f, .045f}, .014f, SURF_STONE, 150), {{s * .02f, hy + .04f, hz + .01f}, quatAxis({1, 0, 0}, .25f)});
    if (kind == 1) { b.append(box({.03f, .52f, .012f}, .01f, SURF_STONE, 150), at({0, .5f, .34f})); b.append(box({.16f, .025f, .025f}, .01f, SURF_STONE, 150), at({0, .96f, .34f})); b.append(ball({.045f, .045f, .045f}, 8, 6, SURF_STONE), at({0, 1.16f, .34f})); b.append(cyl(.02f, .96f, 1.14f, 6, SURF_STONE), at({0, 0, .34f})); }
    if (kind == 2) { b.append(tube({{.36f, .02f, .3f}, {.36f, 1.f, .26f}, {.34f, 2.05f, .22f}}, .025f, 6, SURF_STONE)); b.append(tube(bezier({.34f, 2.0f, .22f}, {.1f, 2.2f, .26f}, {-.3f, 2.1f, .3f}, {-.5f, 1.75f, .3f}, 8), {.035f, .06f, .07f, .065f, .055f, .045f, .03f, .015f, 0}, 4, SURF_STONE, false, 20)); }
    if (!headless) {
        if (kind == 1) { b.append(lathe({{.09f, 1.55f}, {.13f, 1.6f}, {.14f, 1.78f}, {.11f, 1.9f}, {.03f, 1.97f}}, 12, SURF_STONE, 30)); b.append(box({.1f, .012f, .02f}, .004f, SURF_STONE, 5), at({0, 1.76f, .128f})); b.append(box({.008f, .14f, .02f}, .004f, SURF_STONE, 160), at({0, 1.72f, .135f})); }
        else {
            CpuMesh hd = ball({.105f, .135f, .11f}, 10, 8, SURF_STONE, kind == 2 ? 8 : 130); b.append(hd, at({0, 1.70f, .03f}));
            CpuMesh hood = ball({1, 1, 1}, 14, 10, SURF_STONE, 128);   // cowl: a shell pushed in at the front
            warp(hood, [](V3 q) { float k = ss(.45f, .95f, normalize(q).z); V3 o{q.x * .165f, q.y * .2f, q.z * .175f}; if (o.y > 0) o.z -= o.y * .15f; o.z -= k * .15f; return o; });
            tintBy(hood, [](const Vtx& v) { return v.p.z > 0 && fabsf(v.p.x) < .09f && v.p.y < .12f && v.p.y > -.14f ? .3f : 1.f; }); b.append(hood, at({0, 1.70f, -.005f}));
            if (kind == 2) for (float s : {-1.f, 1.f}) b.append(ball({.022f, .02f, .012f}, 6, 4, SURF_STONE, 190), at({s * .04f, 1.71f, .135f}));
        }
    } else { Rng r(seed); b.append(moved(lathe({{.09f, 1.5f}, {.085f, 1.6f}, {.05f, 1.63f}}, 7, SURF_STONE, 10, .4f, 1, 1, 150), at({}))); }
    m.append(p, at({})); m.append(b, at({0, 1.02f, 0}));
    (void)f; return scaled(m, V3{1, 1, 1} * (h / 3.f));
}

CpuMesh spectator(uint32_t seed) {
    Rng r(seed); CpuMesh m; float h = r.range(1.45f, 1.8f), w = r.range(.22f, .32f); uint8_t sh = (uint8_t)r.range(60, 175);
    Soup s; std::vector<Ring> rg; for (V3 k : {V3{0, w * 1.15f, 0}, V3{h * .5f, w * .85f, 0}, V3{h * .78f, w, 0}, V3{h * .86f, w * .4f, 0}}) { Ring g; for (int j = 0; j < 7; j++) { float a = 2 * PI * j / 7; g.push_back({sinf(a) * k.y, k.x, cosf(a) * k.y * .7f}); } rg.push_back(g); }
    s.loft(rg, SURF_CLOTH, sh); m = s.done(40);
    m.append(ball({.095f, .125f, .105f}, 6, 5, SURF_CLOTH, 170), at({0, h * .93f, .02f}));
    int hat = r.i(4);
    if (hat == 0) m.append(lathe({{.24f, h * .96f}, {.12f, h * .985f}, {.09f, h * 1.08f}}, 7, SURF_CLOTH, 20, 0, 1, 1, 70)); else if (hat == 1) m.append(lathe({{.15f, h * .9f}, {.13f, h * 1.02f}, {.01f, h * 1.14f}}, 6, SURF_CLOTH, 30, 0, 1, 1, sh));
    int pose = r.i(3);
    for (float q : {-1.f, 1.f}) if (pose == 2 || (pose == 1 && q > 0)) {
        V3 e{q * w * 1.25f, h * r.range(.88f, 1.0f), .08f}, t{q * w * r.range(.7f, 1.4f), h * r.range(1.12f, 1.28f), .1f};
        m.append(tube({{q * w * .8f, h * .76f, 0}, e, t}, {.06f, .05f, .04f}, 4, SURF_CLOTH, false, 50, sh));
        if (r.chance(.25f)) m.append(box({.02f, .28f, .02f}, 0, SURF_WOOD, 60), at(t + V3{0, .12f, 0}));
    }
    return m;
}
CpuMesh crow(uint32_t seed) {
    Rng r(seed); float up = r.range(0, .5f); CpuMesh m = moved(ball({.055f, .06f, .12f}, 8, 6, SURF_CLOTH, 14), {{0, .1f, 0}, quatAxis({1, 0, 0}, -.35f)});
    m.append(ball({.038f, .04f, .045f}, 7, 5, SURF_CLOTH, 14), at({0, .18f, .09f})); m.append(cone({0, .178f, .12f}, {0, .165f, .19f}, .015f, 4, SURF_CLOTH, 20, 30));
    m.append(extrude({{-.03f, 0}, {-.045f, -.13f}, {.045f, -.13f}, {.03f, 0}}, -.006f, .006f, .002f, SURF_CLOTH, 20, 12), {{0, .08f, -.09f}, quatAxis({1, 0, 0}, 1.2f)});
    for (float s : {-1.f, 1.f}) { m.append(extrude({{0, 0}, {s * .05f, .02f}, {s * (.06f + up * .3f), -.1f + up * .3f}, {s * .02f, -.13f}}, -.008f, .008f, .003f, SURF_CLOTH, 20, 18), {{s * .045f, .13f, 0}, quatAxis({1, 0, 0}, .9f)}); m.append(tube({{s * .02f, .06f, .01f}, {s * .022f, 0, .02f}}, .005f, 4, SURF_CLOTH, false, 40)); }
    return m;
}
CpuMesh deadTree(float h, uint32_t seed) {
    Rng r(seed); CpuMesh m;
    std::function<void(V3, V3, float, float, int)> grow = [&](V3 p, V3 d, float len, float rad, int lvl) {
        std::vector<V3> path{p}; std::vector<float> rr{rad}; int n = lvl ? 3 : 5;
        for (int k = 1; k <= n; k++) { d = normalize(d + r.unit() * (lvl ? .38f : .24f) + V3{0, .06f, 0}); p += d * (len / n); path.push_back(p); rr.push_back(rad * lf(1, lvl >= 2 ? .05f : .42f, (float)k / n)); }
        CpuMesh t = tube(path, rr, lvl == 0 ? 8 : lvl == 1 ? 5 : 4, SURF_WOOD, false, 32, (uint8_t)(lvl ? 80 : 95));
        if (!lvl) { warp(t, [&](V3 q) { float a = atan2f(q.x, q.z), k = 1 + .55f * std::max(0.f, 1 - (q.y - path[0].y) / (h * .16f)) * (.6f + .4f * cosf(a * 4)); V3 c = path[0]; return V3{c.x + (q.x - c.x) * k, q.y, c.z + (q.z - c.z) * k}; }); }
        m.append(t);
        if (lvl >= 3) return;
        int kids = lvl == 0 ? 5 : lvl == 1 ? 3 : 2;
        for (int k = 0; k < kids; k++) { int at = lvl ? std::min(n, 1 + r.i(n)) : 2 + k % (n - 1); V3 s = normalize(cross(d, r.unit())); grow(path[at], normalize(d * .45f + s * .9f + V3{0, .25f, 0}), len * r.range(.5f, .72f), std::max(.008f, rr[at] * .62f), lvl + 1); }
    };
    grow({0, -.05f, 0}, {0, 1, 0}, h * .55f, h * .045f, 0);
    return m;
}
CpuMesh gravestone(int kind, uint32_t seed) {
    Rng r(seed); CpuMesh m; float h = r.range(.7f, 1.05f), w = r.range(.26f, .36f);
    if (kind == 0) { std::vector<V2> p{{-w, -.2f}, {w, -.2f}, {w, h * .7f}}; for (int k = 1; k < 6; k++) { float a = PI * k / 6; p.push_back({cosf(a) * w, h * .7f + sinf(a) * w * .9f}); } p.push_back({-w, h * .7f}); m = extrude(p, -.08f, .08f, .025f, SURF_STONE, 30); for (int k = 0; k < 3; k++) m.append(box({w * r.range(.4f, .65f), .012f, .01f}, .003f, SURF_STONE, 45), at({0, h * (.62f - .16f * k), .08f})); }
    else if (kind == 1) { m.append(box({.075f, h * .75f, .06f}, .02f, SURF_STONE), at({0, h * .55f, 0})); m.append(box({w, .075f, .055f}, .02f, SURF_STONE, 135), at({0, h * .92f, 0})); }
    else { m = extrude({{-w, -.2f}, {w, -.2f}, {w * .95f, h * .42f}, {w * .3f, h * .66f}, {0, h * .5f}, {-w * .5f, h * .78f}, {-w * .98f, h * .6f}}, -.08f, .08f, .025f, SURF_STONE, 20); }
    return moved(m, {{}, QuaternionMultiply(quatAxis({1, 0, 0}, r.range(-.12f, .12f)), quatAxis({0, 0, 1}, r.range(-.12f, .12f)))});
}
CpuMesh banner(float w, float h, int em, uint32_t seed) {
    Rng r(seed); float ph = r.range(0, 6); const int NX = 8, NY = 10; Soup s; float th = .008f;
    auto P = [&](int i, int j, float z) { float u = i / (float)NX * 2 - 1, v = j / (float)NY, tail = j == NY ? (1 - fabsf(fmodf(i / 2.f, 2.f) - 1)) * h * .1f : 0; return V3{u * w * .5f, -v * h - tail, z + (.035f + .05f * v) * w * sinf(u * 5 + ph + v * 1.5f)}; };
    for (int j = 0; j < NY; j++) for (int i = 0; i < NX; i++) {
        float u = (i + .5f) / NX * 2 - 1, v = (j + .5f) / NY; bool dark = fabsf(u) > .75f || v < .08f; float cy = v * h / w - .85f;
        if (em == 0) dark ^= fabsf(u) < .14f || fabsf(cy + .1f) < .14f; else if (em == 1) dark ^= u > 0; else if (em == 2) dark ^= fabsf(u) + fabsf(cy) < .55f; else dark ^= (int)(v * 6) & 1;
        uint8_t sh = dark ? 45 : 150;
        s.quad(P(i, j + 1, th), P(i + 1, j + 1, th), P(i + 1, j, th), P(i, j, th), SURF_CLOTH, sh); s.quad(P(i, j, -th), P(i + 1, j, -th), P(i + 1, j + 1, -th), P(i, j + 1, -th), SURF_CLOTH, sh);
    }
    for (int i = 0; i < NX; i++) { s.quad(P(i, 0, th), P(i + 1, 0, th), P(i + 1, 0, -th), P(i, 0, -th), SURF_CLOTH, 60); s.quad(P(i, NY, -th), P(i + 1, NY, -th), P(i + 1, NY, th), P(i, NY, th), SURF_CLOTH, 60); }
    for (int j = 0; j < NY; j++) { s.quad(P(0, j, th), P(0, j, -th), P(0, j + 1, -th), P(0, j + 1, th), SURF_CLOTH, 60); s.quad(P(NX, j, -th), P(NX, j, th), P(NX, j + 1, th), P(NX, j + 1, -th), SURF_CLOTH, 60); }
    CpuMesh m = s.done(50); m.append(tube({{-w * .58f, 0, 0}, {w * .58f, 0, 0}}, .028f, 6, SURF_WOOD, false, 80)); for (float q : {-1.f, 1.f}) m.append(ball({.05f, .05f, .05f}, 6, 5, SURF_GOLD), at({q * w * .6f, 0, 0}));
    return m;
}
CpuMesh column(float r, float h, bool cap, float brk, uint32_t seed) {
    Rng g(seed); CpuMesh m; m.append(box({r * 1.4f, .12f, r * 1.4f}, .04f, SURF_STONE, 118), at({0, .12f, 0}));
    m.append(lathe({{r * 1.3f, .24f}, {r * 1.34f, .3f}, {r * 1.3f, .37f}, {r * 1.1f, .4f}, {r * 1.16f, .46f}, {r * 1.1f, .52f}, {r * .95f, .54f}}, 16, SURF_STONE, 28));
    float top = brk > 0 ? brk : h - (cap ? .55f : 0); const int seg = 20; std::vector<Ring> rg; int n = std::max(2, (int)((top - .52f) / .8f)); float tx = g.range(-.35f, .35f), tz = g.range(-.35f, .35f);
    for (int k = 0; k <= n; k++) { float y = lf(.52f, top, (float)k / n); Ring q; for (int j = 0; j < seg; j++) { float a = 2 * PI * j / seg, f = r * (j & 1 ? .885f : 1.f) * (1 - .06f * y / h), yy = y; if (brk > 0 && k == n) yy += sinf(a) * tx + cosf(a) * tz + g.range(-.09f, .09f); q.push_back({sinf(a) * f, yy, cosf(a) * f}); } rg.push_back(q); }
    Soup s; for (size_t k = 0; k + 1 < rg.size(); k++) for (int j = 0; j < seg; j++) s.quad(rg[k][j], rg[k][(j + 1) % seg], rg[k + 1][(j + 1) % seg], rg[k + 1][j], SURF_STONE, (uint8_t)(j & 1 ? 105 : 128)); s.cap(rg.front(), true, SURF_STONE); s.cap(rg.back(), false, SURF_STONE, 165);
    CpuMesh sh = s.done(18); m.append(sh);
    if (cap && brk <= 0) { m.append(lathe({{r * .94f, top - .02f}, {r * 1.08f, top + .03f}, {r * .98f, top + .08f}, {r * 1.05f, top + .14f}, {r * 1.4f, top + .4f}}, 12, SURF_STONE, 25)); for (int k = 0; k < 8; k++) { float a = k * PI / 4; m.append(moved(extrude({{-.09f, 0}, {.09f, 0}, {.07f, .2f}, {0, .3f}, {-.07f, .2f}}, -.02f, .03f, .015f, SURF_STONE, 20, 145), {{sinf(a) * r * 1.1f, top + .1f, cosf(a) * r * 1.1f}, QuaternionMultiply(quatYaw(a), quatAxis({1, 0, 0}, .4f))})); } m.append(box({r * 1.45f, .08f, r * 1.45f}, .03f, SURF_STONE, 140), at({0, top + .47f, 0})); }
    return m;
}
CpuMesh arch(float in, float sy, float th, float dep, bool pointed, uint32_t seed, float keep) {
    Rng r(seed); CpuMesh m;
    for (float s : {-1.f, 1.f}) { float y = 0, full = s > 0 && keep < .5f ? sy * .55f : sy; int k = 0; while (y < full - .05f) { float h = std::min(full - y, r.range(.3f, .5f)); if (full - y - h < .15f) h = full - y; m.append(stone({th * .5f * (k & 1 ? 1.f : .95f), h * .5f, dep * .5f}, .035f, r, .02f), at({s * (in + th * .5f), y + h * .5f, 0})); y += h; k++; } if (full == sy) m.append(box({th * .62f, .07f, dep * .58f}, .03f, SURF_STONE, 145), at({s * (in + th * .5f), sy + .07f, 0})); }
    float y0 = sy + .14f; int n = pointed ? 7 : 11;
    auto vous = [&](V2 c, float R, float a0, float a1) { for (int k = 0; k < n; k++) { float a = lf(a0, a1, (float)k / n) + .008f, b = lf(a0, a1, (k + 1.f) / n) - .008f, o = R + th * r.range(.92f, 1.06f); m.append(extrude({{c.x + cosf(a) * R, c.y + sinf(a) * R}, {c.x + cosf(a) * o, c.y + sinf(a) * o}, {c.x + cosf(b) * o, c.y + sinf(b) * o}, {c.x + cosf(b) * R, c.y + sinf(b) * R}}, -dep * .5f + r.f() * .03f, dep * .5f - r.f() * .03f, .025f, SURF_STONE, 20, (uint8_t)r.range(108, 146))); } };
    if (!pointed) { float a0 = keep < 1 ? PI * (1 - keep) : 0; n = std::max(2, (int)(n * keep)); vous({0, y0}, in, a0, PI); }
    else { float R = in * 2 * .92f, cx = R - in, top = acosf(cx / R); vous({cx, y0}, R, PI, PI - top + .01f); if (keep >= 1) { vous({-cx, y0}, R, top - .01f, 0); float ay = y0 + sqrtf(R * R - cx * cx); m.append(extrude({{0, ay - .06f}, {th * .34f, ay + th * .30f}, {th * .30f, ay + th * 1.35f}, {-th * .30f, ay + th * 1.35f}, {-th * .34f, ay + th * .30f}}, -dep * .56f, dep * .56f, .03f, SURF_STONE, 20, 150)); } }
    return m;
}
CpuMesh carcass(float h, uint32_t seed) {
    // half a pig: split side with ribs toward +Z
    Rng r(seed); CpuMesh m; float k = h / 1.5f; m.append(tube(bezier({0, .1f, 0}, {.0f, -.06f, .09f}, {0, -.2f, .08f}, {0, -.16f, -.03f}, 7), .014f, 5, SURF_METAL));
    std::vector<Ring> rg; struct S { float y, x, z, ox; };
    for (S s : {S{-.10f, .03f, .035f, .0f}, S{-.2f, .055f, .05f, .01f}, S{-.42f, .13f, .12f, .02f}, S{-.6f, .19f, .16f, .0f}, S{-.85f, .2f, .17f, 0}, S{-1.1f, .21f, .18f, .01f}, S{-1.3f, .19f, .17f, .01f}, S{-1.42f, .12f, .12f, .02f}, S{-1.5f, .06f, .06f, .02f}}) { Ring g; for (int j = 0; j < 12; j++) { float a = 2 * PI * j / 12, z = cosf(a) * s.z; if (z > 0) z *= .35f; g.push_back({(sinf(a) * s.x + s.ox) * k, s.y * k, z * k}); } rg.push_back(g); }
    Soup s; s.loft(rg, SURF_SKIN, 135); CpuMesh b = s.done(45); tintBy(b, [](const Vtx& v) { return v.n.z > .5f ? .45f : 1.f; }); m.append(b);
    for (int j = 0; j < 8; j++) { float y = -(.62f + j * .085f) * k; m.append(tube(bezier({-.16f * k, y, .035f * k}, {-.08f * k, y + .02f, .075f * k}, {.08f * k, y - .01f, .08f * k}, {.17f * k, y - .05f * k, .04f * k}, 5), .013f * k, 4, SURF_BONE)); }
    m.append(tube({{-.17f * k, -.45f * k, .03f * k}, {-.175f * k, -.9f * k, .045f * k}, {-.15f * k, -1.32f * k, .04f * k}}, .024f * k, 5, SURF_BONE)); m.append(tube(bezier({.12f * k, -1.25f * k, 0}, {.2f * k, -1.4f * k, .02f}, {.18f * k, -1.55f * k, .04f}, {.16f * k, -1.7f * k, .05f}, 4), {.06f * k, .05f * k, .035f * k, .028f * k, .022f * k}, 6, SURF_SKIN));
    (void)r; return m;
}
CpuMesh torch() {
    CpuMesh m = box({.06f, .1f, .015f}, .01f, SURF_METAL, 100); m.append(tube({{0, -.02f, 0}, {0, -.05f, .12f}, {0, .02f, .16f}}, .013f, 5, SURF_METAL, false, 100)); m.append(moved(lathe({{.016f, -.25f}, {.022f, .1f}, {.045f, .16f}, {.05f, .26f}, {.03f, .28f}}, 8, SURF_WOOD, 30, 0, 1, 1, 80), {{0, .05f, .17f}, quatAxis({1, 0, 0}, .25f)}));
    m.append(flame(.34f, 3), at({0, .3f, .24f})); return m;
}
CpuMesh plank(float len, float w, float t, Rng& r) {
    CpuMesh m = box({len * .5f, t * .5f, w * .5f}, std::min(t, w) * .18f, SURF_WOOD, (uint8_t)r.range(95, 150)); float a = r.range(-.02f, .02f), b = r.range(-.01f, .01f);
    for (auto& v : m.v) { float u = v.p.x / len; v.p.z += a * u; v.p.y += b * (1 - 4 * u * u) * .5f; } return m;
}
CpuMesh beam(V3 a, V3 b, float w, float h, uint8_t surf) {
    V3 d = b - a; float l = length(d); V3 x = normalize(d), z = normalize(cross(x, fabsf(x.y) > .95f ? V3{0, 0, 1} : V3{0, 1, 0})), y = cross(z, x);
    return moved(box({l * .5f, h * .5f, w * .5f}, std::min(w, h) * .12f, surf, 112), {(a + b) * .5f, quatFromUpSide(y, x)});
}
CpuMesh wheel(float r, int sp) {
    CpuMesh m; int n = 14; for (int k = 0; k < n; k++) { float a = 2 * PI * k / n, b = 2 * PI * (k + 1) / n - .012f, i = r * .86f; m.append(extrude({{cosf(a) * i, sinf(a) * i}, {cosf(a) * r, sinf(a) * r}, {cosf(b) * r, sinf(b) * r}, {cosf(b) * i, sinf(b) * i}}, -.05f, .05f, .012f, SURF_WOOD, 20, (uint8_t)(k & 1 ? 100 : 125))); }
    for (int k = 0; k < sp; k++) { float a = 2 * PI * k / sp; m.append(moved(box({r * .4f, .03f, .025f}, .008f, SURF_WOOD, 115), {{cosf(a) * r * .5f, sinf(a) * r * .5f, 0}, quatAxis({0, 0, 1}, a)})); }
    m.append(moved(lathe({{r * .1f, -.1f}, {r * .16f, -.07f}, {r * .16f, .07f}, {r * .1f, .1f}}, 10, SURF_WOOD, 25), {{}, quatAxis({1, 0, 0}, PI / 2)})); return m;
}
CpuMesh ribcage(float h, uint32_t seed) {
    Rng r(seed); CpuMesh m; int n = 9; std::vector<V3> sp; for (int k = 0; k <= n; k++) { float u = (float)k / n; sp.push_back({0, u * h, -.12f * h * sinf(u * PI)}); }
    for (int k = 0; k < n; k++) m.append(ball({.045f * h, .042f * h, .05f * h}, 6, 5, SURF_BONE, 120), at(sp[k]));
    for (int k = 2; k < n; k++) { float w = h * (.16f + .10f * sinf((k - 1.f) / (n - 1) * PI)); for (float s : {-1.f, 1.f}) if (r.chance(.93f)) m.append(tube(bezier(sp[k], sp[k] + V3{s * w * 1.3f, .02f, -.05f * h}, sp[k] + V3{s * w * 1.5f, -.05f * h, .28f * h}, sp[k] + V3{s * .02f * h, -.10f * h, .30f * h}, 6), {.02f * h, .019f * h, .018f * h, .017f * h, .016f * h, .014f * h, .010f * h}, 4, SURF_BONE)); }
    return m;
}
CpuMesh flame(float h, uint32_t seed) {
    Rng r(seed); CpuMesh m; for (int k = 0; k < 5; k++) { float a = k * 1.26f + r.f(), o = k ? h * .16f : 0, H = h * (k ? r.range(.45f, .75f) : 1); V3 b{sinf(a) * o, 0, cosf(a) * o}, t = b + V3{r.range(-.1f, .1f) * h, H, r.range(-.1f, .1f) * h}; m.append(tube(bezier(b, b + V3{0, H * .35f, 0}, t - V3{r.range(-.15f, .15f) * h, H * .4f, 0}, t, 5), {h * .07f, h * .13f, h * .11f, h * .07f, h * .035f, 0}, 5, SURF_GLOW)); }
    return m;
}
CpuMesh gridBars(float w, float h, int nx, int ny, float r) {
    CpuMesh m; for (int k = 0; k < nx; k++) { float x = lf(-w * .5f, w * .5f, (k + .5f) / nx); m.append(tube({{x, .08f, 0}, {x, h, 0}}, r, 5, SURF_METAL, false, 100)); m.append(cone({x, .09f, 0}, {x, -.04f, 0}, r * 1.6f, 4, SURF_METAL, 20, 120)); }
    for (int k = 0; k < ny; k++) { float y = lf(.3f, h, (k + .5f) / ny); m.append(box({w * .5f, r * 1.2f, r * .8f}, r * .3f, SURF_METAL, 95), at({0, y, 0})); } return m;
}
CpuMesh candle(float h) { CpuMesh m = lathe({{.045f, 0}, {.04f, .02f}, {.032f, .03f}, {.03f, h * .9f}, {.022f, h}}, 7, SURF_BONE, 30, 0, 1, 1, 150); m.append(lathe({{.004f, h}, {.018f, h + .025f}, {0, h + .08f}}, 5, SURF_GLOW)); return m; }
}  // namespace mk
