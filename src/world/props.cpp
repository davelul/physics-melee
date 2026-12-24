#include "world/arena.h"
#include "world/kit.h"
using namespace mk;

static CpuMesh barrel(bool boom) {   // height .92, belly radius .34
    CpuMesh m; const int N = 14; auto R = [](float y) { return .27f + .07f * cosf(y / .46f * 1.25f); };
    for (int k = 0; k < N; k++) {   // staves
        float a0 = 2 * PI * k / N + .012f, a1 = 2 * PI * (k + 1) / N - .012f; std::vector<Ring> rg;
        for (int j = 0; j <= 6; j++) { float y = -.46f + .92f * j / 6, o = R(y), i = o - .035f; rg.push_back({{sinf(a0) * o, y, cosf(a0) * o}, {sinf(a1) * o, y, cosf(a1) * o}, {sinf(a1) * i, y, cosf(a1) * i}, {sinf(a0) * i, y, cosf(a0) * i}}); }
        Soup s; s.loft(rg, SURF_WOOD, (uint8_t)(k % 3 == 0 ? 105 : k % 3 == 1 ? 130 : 145)); m.append(s.done(30));
    }
    for (float y : {-.41f, .41f}) m.append(cyl(R(y) - .02f, y - .02f, y + .02f, N, SURF_WOOD, .004f, 95));
    for (float y : {-.36f, -.16f, .16f, .36f}) m.append(lathe({{R(y) - .012f, y - .028f}, {R(y - .028f) + .009f, y - .026f}, {R(y + .028f) + .009f, y + .026f}, {R(y) - .012f, y + .028f}}, 20, SURF_METAL, 25, 0, 1, 1, 95));
    if (boom) {   // skull brand and a fuse
        for (float s : {0.f, PI}) m.append(moved(skull(.27f, 10), {{sinf(s) * .315f, 0, cosf(s) * .315f}, quatYaw(s)}));
        m.append(tube(bezier({0, .42f, 0}, {0, .56f, 0}, {.05f, .58f, .02f}, {.12f, .52f, .05f}, 6), .012f, 5, SURF_CLOTH, false, 60)); m.append(ball({.028f, .028f, .028f}, 6, 5, SURF_GLOW), at({.12f, .52f, .05f})); m.append(cyl(.05f, .42f, .47f, 8, SURF_METAL, .01f));
    }
    return m;
}

CpuMesh buildPropMesh(PropType t) {
    CpuMesh m; Rng r(77 + t);
    switch (t) {
        case PROP_BARREL: return barrel(false);
        case PROP_EXPLOSIVE: return barrel(true);
        case PROP_SPIKES:   // sits flush; the spikes themselves rise when Prop.x moves up by SPIKE_RISE
            for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { float x = (i - 1.5f) * .36f, z = (j - 1.5f) * .36f; m.append(lathe({{.036f, -.62f}, {.036f, -.12f}, {.05f, -.08f}, {.045f, -.03f}, {0, .0f}}, 6, SURF_METAL, 25, 0, 1, 1, 140), at({x, -.0f, z})); }
            m.append(box({.7f, .025f, .7f}, .008f, SURF_METAL, 70), at({0, -.62f, 0}));
            return m;
        case PROP_SAW: {   // vertical blade, axle along local Z, half sunk in the floor
            const int T = 20; float R = .78f; std::vector<V2> p; for (int k = 0; k < T; k++) { float a = 2 * PI * k / T, b = 2 * PI * (k + .72f) / T; p.push_back({cosf(a) * R * .86f, sinf(a) * R * .86f}); p.push_back({cosf(b) * R, sinf(b) * R}); }
            m = extrude(p, -.011f, .011f, .008f, SURF_METAL, 15, 130); for (float s : {-1.f, 1.f}) { m.append(moved(lathe({{.24f, 0}, {.22f, .02f}, {.1f, .03f}, {.08f, .07f}, {0, .075f}}, 12, SURF_METAL, 25, 0, 1, 1, 100), {{0, 0, s * .01f}, quatAxis({1, 0, 0}, s * PI / 2)})); for (int k = 0; k < 5; k++) { float a = 2 * PI * k / 5; m.append(moved(cyl(.075f, 0, .006f, 10, SURF_METAL, .002f, 12), {{cosf(a) * .43f, sinf(a) * .43f, s * .008f}, quatAxis({1, 0, 0}, s * PI / 2)})); } }
            return m;
        }
        case PROP_BRAZIER: {
            for (int k = 0; k < 3; k++) { float a = 2 * PI * k / 3; V3 o{sinf(a), 0, cosf(a)}; m.append(tube({o * .36f, o * .17f + V3{0, .42f, 0}, o * .22f + V3{0, .78f, 0}, o * .36f + V3{0, .98f, 0}}, {.024f, .02f, .02f, .022f}, 5, SURF_METAL, false, 50, 95)); }
            m.append(lathe({{.1f, .66f}, {.27f, .74f}, {.36f, .9f}, {.38f, .92f}, {.36f, .94f}, {.3f, .9f}, {.0f, .86f}}, 12, SURF_METAL, 28, 0, 1, 1, 85)); std::vector<V3> rg; for (int k = 0; k < 14; k++) { float a = 2 * PI * k / 14; rg.push_back({sinf(a) * .2f, .44f, cosf(a) * .2f}); } m.append(tube(rg, .012f, 4, SURF_METAL, true, 95));
            for (int k = 0; k < 8; k++) { float a = 2 * PI * k / 8; m.append(cone({sinf(a) * .36f, .92f, cosf(a) * .36f}, {sinf(a) * .43f, 1.06f, cosf(a) * .43f}, .022f, 4, SURF_METAL, 20, 110)); }
            for (int k = 0; k < 7; k++) m.append(rock({.09f, .06f, .08f}, 0, r, .3f, k & 1 ? SURF_GLOW : SURF_STONE), at({sinf(k * .9f) * .19f, .92f, cosf(k * .9f) * .19f}, k)); m.append(flame(.6f, 5), at({0, .9f, 0}));
            return m;
        }
        case PROP_CAGE: {   // person-sized, centred
            const float R = .34f; for (int k = 0; k < 9; k++) { float a = 2 * PI * k / 9; V3 o{sinf(a), 0, cosf(a)}; m.append(tube({o * (R * .55f) - V3{0, .62f, 0}, o * R - V3{0, .5f, 0}, o * R + V3{0, .32f, 0}, o * (R * .6f) + V3{0, .52f, 0}, o * .03f + V3{0, .6f, 0}}, .014f, 4, SURF_METAL, false, 100)); }
            for (float y : {-.5f, -.08f, .32f}) m.append(lathe({{R - .012f, y - .022f}, {R + .018f, y - .022f}, {R + .018f, y + .022f}, {R - .012f, y + .022f}, {R - .012f, y - .022f}}, 18, SURF_METAL, 25, 0, 1, 1, 110)); m.append(cyl(R * .6f, -.64f, -.6f, 12, SURF_METAL, .008f, 80)); m.append(ball({.05f, .04f, .05f}, 6, 5, SURF_METAL), at({0, .61f, 0}));
            return m;
        }
        case PROP_COLUMN: {   // lies along local X
            const int seg = 20; std::vector<Ring> rg; for (int k = 0; k <= 2; k++) { Ring q; for (int j = 0; j < seg; j++) { float a = 2 * PI * j / seg, f = .36f * (j & 1 ? .885f : 1.f), e = k == 0 ? -1.f : k == 2 ? 1.f : 0.f; q.push_back({e * (.6f + r.range(-.05f, .05f)) + e * .06f * sinf(a), cosf(a) * f, sinf(a) * f}); } rg.push_back(q); }
            Soup s; for (int k = 0; k < 2; k++) for (int j = 0; j < seg; j++) s.quad(rg[k][j], rg[k][(j + 1) % seg], rg[k + 1][(j + 1) % seg], rg[k + 1][j], SURF_STONE, (uint8_t)(j & 1 ? 100 : 128)); s.cap(rg[0], true, SURF_STONE, 160); s.cap(rg[2], false, SURF_STONE, 160); return s.done(18);
        }
        case PROP_STATUE_HEAD: return stoneHead(.85f);
        case PROP_PENDULUM: {   // pivot at the origin, crescent blade at -PENDULUM_LEN, edge in the local XY plane
            const float L = PENDULUM_LEN; m.append(lathe({{.035f, -L + .5f}, {.045f, -L * .5f}, {.035f, 0}}, 8, SURF_METAL, 40, 0, 1, 1, 95)); for (int k = 1; k < 5; k++) m.append(lathe({{.045f, -L * k / 5 - .05f}, {.075f, -L * k / 5}, {.045f, -L * k / 5 + .05f}}, 8, SURF_METAL, 25)); m.append(cyl(.13f, -.2f, .2f, 12, SURF_METAL, .03f, 90), Xform{{}, quatAxis({1, 0, 0}, PI / 2)});
            const int n = 18; std::vector<Ring> rg; for (int k = 0; k <= n; k++) { float u = 2.f * k / n - 1, a = u * 1.15f, ro = PENDULUM_BLADE, ri = ro * (1 - .62f * (1 - powf(fabsf(u), 2.2f))); V3 c{0, -L + ro, 0}; V3 d{sinf(a), -cosf(a), 0}; V3 e = c + d * ro, b = c + d * std::min(ri, ro - .004f), q = lerp(b, e, .72f); float th = .02f * (1 - .7f * fabsf(u)); rg.push_back({e, q + V3{0, 0, th * .55f}, b + V3{0, 0, th}, b - V3{0, 0, th}, q - V3{0, 0, th * .55f}}); }
            Soup s; for (int k = 0; k < n; k++) for (int j = 0; j < 5; j++) s.quad(rg[k][j], rg[k][(j + 1) % 5], rg[k + 1][(j + 1) % 5], rg[k + 1][j], SURF_METAL, j == 0 || j == 4 ? 175 : 112); s.cap(rg[0], true, SURF_METAL); s.cap(rg[n], false, SURF_METAL); m.append(s.done(12));
            m.append(box({.09f, .16f, .045f}, .02f, SURF_METAL, 90), at({0, -L + PENDULUM_BLADE * .55f + .1f, 0})); return m;
        }
        default: return box({.3f, .3f, .3f}, .03f, SURF_WOOD);
    }
}
