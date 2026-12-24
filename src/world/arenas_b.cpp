#include "world/arena_kit.h"
#include "world/hazards.h"
#include <tuple>
using namespace mk;
namespace {
float lf(float a, float b, float t) { return a + (b - a) * t; }
V3 polar(float ang, float r, float y = 0) { return {sinf(ang) * r, y, cosf(ang) * r}; }
const V3 UP{0, 1, 0};
void barrels(ArenaMaker& m, int n, int boom, float minR, float maxR) {
    V3 p; for (int k = 0; k < n + boom; k++) if (m.spot(.4f, minR, maxR, p)) m.prop(k < n ? PROP_BARREL : PROP_EXPLOSIVE, p + V3{0, .46f, 0}, m.r.range(0, 6));
}
CpuMesh anvil(float s) {   // on a stump, height ~.95 at s = 1
    auto sec = [](float x, float h0, float h1, float w) { float b = std::min(.02f, w * .3f); return Ring{{x, h0, w - b}, {x, h0 + b, w}, {x, h1 - b, w}, {x, h1, w - b}, {x, h1, -w + b}, {x, h1 - b, -w}, {x, h0 + b, -w}, {x, h0, -w + b}}; };
    CpuMesh m = lathe({{.36f, 0}, {.31f, .1f}, {.30f, .5f}, {.27f, .54f}}, 10, SURF_WOOD, 35, 0, 1, 1, 105); m.append(lathe({{.31f, .36f}, {.33f, .37f}, {.33f, .42f}, {.31f, .43f}}, 14, SURF_METAL, 25, 0, 1, 1, 95));
    Soup t; t.loft({sec(-.32f, .85f, .94f, .10f), sec(-.12f, .78f, .94f, .12f), sec(.16f, .77f, .94f, .12f), sec(.165f, .78f, .91f, .10f), sec(.3f, .81f, .91f, .075f), sec(.42f, .85f, .91f, .045f), sec(.54f, .885f, .905f, .01f)}, SURF_METAL, 125); m.append(t.done(18));
    std::vector<Ring> rg; for (auto [y, x, z] : {std::tuple{.53f, .24f, .17f}, {.58f, .24f, .17f}, {.64f, .16f, .10f}, {.72f, .13f, .08f}, {.80f, .18f, .11f}}) { float q = .03f; rg.push_back({{x, y, z - q}, {x, y, -z + q}, {x - q, y, -z}, {-x + q, y, -z}, {-x, y, -z + q}, {-x, y, z - q}, {-x + q, y, z}, {x - q, y, z}}); } Soup f; f.loft(rg, SURF_METAL, 108); m.append(f.done(18));
    return scaled(m, {s, s, s});
}
CpuMesh gear(float r, float t, int n) { std::vector<V2> p; for (int k = 0; k < n; k++) for (auto [o, q] : {std::pair{0.f, .84f}, {.22f, .84f}, {.32f, 1.f}, {.62f, 1.f}, {.72f, .84f}}) { float a = 2 * PI * (k + o) / n; p.push_back({cosf(a) * r * q, sinf(a) * r * q}); } CpuMesh m = extrude(p, -t, t, t * .3f, SURF_METAL, 15, 105); for (float s : {-1.f, 1.f}) { m.append(moved(cyl(r * .2f, 0, t * .8f, 12, SURF_METAL, t * .2f, 135), {{0, 0, s * t}, quatAxis({1, 0, 0}, s * PI / 2)})); for (int k = 0; k < 5; k++) { float a = 2 * PI * k / 5; m.append(moved(cyl(r * .17f, 0, .006f, 10, SURF_METAL, 0, 8), {{cosf(a) * r * .52f, sinf(a) * r * .52f, s * t}, quatAxis({1, 0, 0}, s * PI / 2)})); } } return m; }
}  // namespace

// ------------------------------------------------------------------------------------------------ 4 Smia
std::shared_ptr<const ArenaDef> arenaSmia(uint16_t id, uint32_t seed) {
    const float RI = LAVA_R0, W = LAVA_R1; ArenaMaker m(id, seed, "Smia", RI, {.35f, -.78f, .5f}, 2); Rng& r = m.r;
    m.floorTilesRound(0, 2.2f, 0, 2.2f, false); m.floorTilesRound(2.2f, RI, 0, 1.35f, true);
    // iron inlay: hammer and tongs of the guild, plus a rim that warns the feet
    for (int k = 0; k < 40; k++) { float a = (k + .5f) * 2 * PI / 40; m.vis(box({RI * tanf(PI / 40) - .01f, .03f, .16f}, .012f, SURF_METAL, 105), polar(a, RI - .17f, -.026f), a); if (k % 2) m.vis(ball({.035f, .02f, .035f}, 6, 4, SURF_METAL, 150), polar(a, RI - .17f, .004f)); }
    // the moat: a shallow bed (you can climb out, if you still have feet), crust plates drifting on the glow
    { Soup s; const int N = 56; for (int k = 0; k < N; k++) { float a = 2 * PI * k / N, b = 2 * PI * (k + 1) / N; s.quad(polar(a, RI - .02f, LAVA_Y), polar(a, W, LAVA_Y), polar(b, W, LAVA_Y), polar(b, RI - .02f, LAVA_Y), SURF_GLOW); s.quad(polar(a, RI, LAVA_Y - .2f), polar(b, RI, LAVA_Y - .2f), polar(b, RI, 0), polar(a, RI, 0), SURF_STONE, 70); } m.vis(s.done(5, false)); m.floors.push_back({ArenaCollider::CYLINDER, at({0, -1.33f, 0}), {W + .8f, 1, W + .8f}, nullptr}); }
    for (int k = 0; k < 64; k++) { float a = r.range(0, 6.28f), d = r.range(RI + .3f, W - .2f); CpuMesh c = rock({r.range(.18f, .45f), .05f, r.range(.18f, .4f)}, 1, r, .35f); tint(c, .45f); m.vis(c, polar(a, d, LAVA_Y + .015f), r.range(0, 6)); }
    // bridges
    const float G[4] = {0, PI / 2, PI, -PI / 2}; std::vector<ArenaMaker::Gap> gaps;
    for (float g : G) { gaps.push_back({g, 1.5f / W}); V3 c = polar(g, (RI + W) * .5f + .1f, -.16f); float hl = (W - RI) * .5f + .3f; m.vis(box({1.3f, .16f, hl}, .03f, SURF_METAL, 118), c, g); m.floors.push_back({ArenaCollider::BOX, at(c, g), {1.3f, .16f, hl}, nullptr}); for (int k = 0; k < 7; k++) m.vis(box({1.2f, .006f, .05f}, .004f, SURF_METAL, 150), polar(g, RI + .1f + k * .42f, .006f), g); for (float s : {-1.f, 1.f}) for (int k = 0; k < 6; k++) m.vis(ball({.04f, .03f, .04f}, 6, 4, SURF_METAL, 165), polar(g, RI + .1f + k * .5f, .005f) + yawRight(g) * (s * 1.22f)); }
    m.roundWall(W, 1, 1.25f, .62f, [&, ph = r.range(0, 6)](float t) { return 4.2f + 1.2f * sinf(t * 4 + ph) + .8f * sinf(t * 9); }, gaps);
    for (float g : G) m.gate(polar(g, W + .05f), g + PI, 2.3f, 2.5f);
    // between the gates: furnace mouths, bellows, gears and a trip hammer
    for (int k = 0; k < 4; k++) {
        float a = PI / 4 + k * PI / 2; V3 c = polar(a, W + .05f), in = yawForward(a + PI), s = yawRight(a);
        if (k % 2 == 0) {   // blast furnace as a face: the mouth is the tap hole
            m.vis(arch(1.1f, 1.2f, .5f, .8f, false, r.next()), c + in * .1f, a + PI); m.vis(box({1.1f, 1.1f, .1f}, 0, SURF_GLOW), c + UP * 1.1f - in * .25f, a); for (int q = -2; q <= 2; q++) m.vis(cone(c + s * (q * .42f) + UP * (2.25f - .08f * q * q) + in * .1f, c + s * (q * .40f) + UP * (1.62f - .05f * q * q) + in * .15f, .13f, 4, SURF_METAL, 20, 105));
            for (float q : {-1.f, 1.f}) { m.vis(moved(cone({0, 0, 0}, {0, 0, .1f}, .34f, 3, SURF_GLOW), {c + s * (q * .75f) + UP * 3.1f + in * .1f, QuaternionMultiply(quatYaw(a + PI), quatAxis({0, 0, 1}, q * .5f))})); m.vis(beam(c + s * (q * .3f) + UP * 3.25f + in * .2f, c + s * (q * 1.35f) + UP * 3.75f + in * .2f, .3f, .24f, SURF_STONE)); }
            m.vis(lathe({{1.5f, 3.6f}, {1.1f, 4.4f}, {.85f, 8.5f}, {1.05f, 8.7f}, {1.05f, 9.1f}, {.7f, 9.1f}, {.7f, 8.9f}, {0, 8.9f}}, 12, SURF_STONE, 28, 0, 1, 1, 110), c - in * .9f); m.vis(flame(1.6f, k), c - in * .9f + UP * 8.9f);
            m.vis(box({.5f, .1f, .9f}, .04f, SURF_STONE, 90), c + in * .6f - UP * .2f, a); m.vis(box({.3f, .02f, .92f}, 0, SURF_GLOW), c + in * .6f - UP * .11f, a);
        } else {
            for (auto [x, y, R, n] : {std::tuple{-1.3f, 2.6f, 1.25f, 16}, {.72f, 3.35f, .92f, 12}, {.35f, 1.75f, .7f, 9}}) m.vis(gear(R, .09f, n), {c + s * x + UP * y + in * .16f, QuaternionMultiply(quatYaw(a), quatAxis({0, 0, 1}, x))});
            m.vis(chain(c + s * 1.6f + UP * 4.4f + in * .25f, c + s * 1.6f + UP * 1.4f + in * .25f, .22f, .022f)); m.vis(chain(c + s * 2.1f + UP * 4.2f + in * .25f, c + s * 2.1f + UP * 2.2f + in * .25f, .22f, .022f)); m.vis(anvil(.8f), c + s * 1.6f + UP * .72f + in * .3f, a);
            for (int q = 0; q < 6; q++) { V3 p = c - s * (2.7f + q * .24f) + in * .12f; m.vis(box({.03f, .55f, .008f}, .006f, SURF_METAL, 150), at(p + UP * 1.6f, a)); m.vis(box({.11f, .018f, .018f}, .006f, SURF_METAL, 110), at(p + UP * 2.18f, a)); m.vis(cyl(.017f, 2.2f, 2.42f, 6, SURF_LEATHER), p); } m.vis(beam(c - s * 2.5f + UP * 2.05f + in * .06f, c - s * 4.1f + UP * 2.05f + in * .06f, .06f, .09f));
        }
    }
    // crucible on a crane over the moat, pouring
    { float a = PI * .75f + .32f * (seed & 1 ? 1.f : -1.f); V3 c = polar(a, W - 1.0f, 4.2f); m.vis(beam(polar(a, W + 1.2f, 7.2f), polar(a, W - 2.2f, 7.2f), .3f, .36f)); m.vis(beam(polar(a, W + .9f, 3.5f), polar(a, W + .9f, 7.4f), .34f, .34f)); m.vis(beam(polar(a, W + .8f, 5.4f), polar(a, W - 1.f, 7.1f), .2f, .2f)); for (float s : {-1.f, 1.f}) m.vis(chain(c + yawRight(a) * (s * .55f) + UP * .5f, c + UP * 2.9f, .2f, .022f)); CpuMesh pot = lathe({{.25f, -.6f}, {.5f, -.5f}, {.62f, .4f}, {.68f, .45f}, {.68f, .52f}, {.56f, .52f}, {.5f, .3f}, {0, .3f}}, 14, SURF_METAL, 28, 0, 1, 1, 85); pot.append(cyl(.52f, .3f, .4f, 14, SURF_GLOW)); m.vis(pot, {c, quatAxis(yawRight(a), .5f)}); V3 l = c + yawForward(a) * -.5f + UP * .28f; m.vis(tube({l, l + yawForward(a) * -.18f - UP * .3f, l + yawForward(a) * -.25f - UP * 1.6f, V3{l.x, LAVA_Y, l.z} + yawForward(a) * -.25f}, {.13f, .11f, .075f, .1f}, 6, SURF_GLOW)); }
    // iron ribs overhead, open to the smoke
    for (int k = 0; k < 6; k++) { float a = k * PI / 3 + PI / 6; m.vis(tube(bezier(polar(a, W + .6f, 4.5f), polar(a, W, 9), polar(a, 7, 11.5f), polar(a, 2.2f, 11.6f), 9), .15f, 6, SURF_METAL, false, 90)); m.vis(chain(polar(a, 6.5f, 11), polar(a, 6.5f, 11 - r.range(2, 5)), .24f, .024f)); } { std::vector<V3> c; for (int k = 0; k < 18; k++) c.push_back(polar(k * PI / 9, 2.2f, 11.6f)); m.vis(tube(c, .2f, 6, SURF_METAL, true, 90)); }
    m.mountains(95, 18, 46, 85); m.ground(W + 1, 95, -.6f, SURF_STONE, 90); m.sun({.35f, .5f, .8f}, 150, 7, 18, true);

    m.players(-6.6f); for (float g : {0.f, PI / 2, -PI / 2}) for (float s : {-.13f, 0.f, .13f}) { V3 e = polar(g + s, 9.6f); m.enemy(e.x, e.z); }
    m.block(0, 0, 2.8f); V3 p; int n = 3 + r.i(2);
    for (int k = 0; k < n; k++) if (m.spot(.55f, 3.9f, 8.6f, p)) { float y = r.range(0, 6); m.vis(anvil(1), p, y); m.colCyl(p, .34f, .55f); m.colBox(at(p + UP * .74f + yawRight(y) * 0.f, y), {.32f, .2f, .13f}); if (r.chance(.6f)) m.vis(moved(box({.05f, .045f, .1f}, .012f, SURF_METAL, 120) + cyl(.016f, 0, .01f, 5, SURF_METAL), {p + UP * .985f, quatYaw(y + .5f)})); }
    if (m.spot(1.f, 4, 8.4f, p)) {   // quenching trough
        float y = r.range(0, PI); CpuMesh t; for (float s : {-1.f, 1.f}) { t.append(box({.95f, .3f, .05f}, .02f, SURF_WOOD, 110), at({0, .32f, s * .34f})); t.append(box({.05f, .3f, .34f}, .02f, SURF_WOOD, 95), at({s * .9f, .32f, 0})); t.append(box({.05f, .33f, .41f}, .015f, SURF_METAL, 105), at({s * .55f, .32f, 0})); } t.append(box({.86f, .2f, .3f}, 0, SURF_METAL, 35), at({0, .3f, 0})); for (int k = 0; k < 4; k++) t.append(box({.022f, .4f, .007f}, .005f, SURF_METAL, 145), {{-.5f + k * .28f, .72f, .05f * k - .1f}, quatAxis({0, 0, 1}, .25f - .1f * k)});
        m.vis(t, p, y); m.colBox(at(p + UP * .32f, y), {.95f, .32f, .4f});
    }
    for (int k = 0; k < 3; k++) if (m.spot(.45f, 5, 9.4f, p)) m.prop(PROP_BRAZIER, p); if (m.spot(.45f, 4, 9, p)) { m.vis(column(.4f, 5, false, 1.5f, r.next()), p); m.colCyl(p, .41f, 1.5f); }
    barrels(m, 2, 3, 5, 9.4f); return m.finish();
}

// ------------------------------------------------------------------------------------------------ 5 Kongens tronsal
std::shared_ptr<const ArenaDef> arenaTronsalen(uint16_t id, uint32_t seed) {
    const float X = 10.5f, Z = 14; ArenaMaker m(id, seed, "Kongens tronsal", 10.5f, {.62f, -.7f, -.36f}, 0); Rng& r = m.r;
    m.floorTilesRect(-X - .4f, X + .4f, -Z - .4f, Z + .4f, 0, 1.25f);
    // chequered runner instead of a carpet: dark slabs down the middle
    for (int k = 0; k < 20; k++) for (int j = 0; j < 2; j++) if ((k + j) & 1) m.vis(box({.62f, .003f, .5f}, 0, SURF_STONE, 48), {-.63f + j * 1.26f, .003f, -11.6f + k * 1.02f});
    m.platform(-4.6f, 4.6f, 10.2f, Z + .2f, .8f, 1.1f); m.stairs({0, 0, 8.76f}, 0, 9.2f, 4, .2f, .36f);
    // side walls: blind pointed arcades with tall windows, end walls solid
    struct W { V3 a, b; }; const W ws[4] = {{{-X, 0, -Z}, {X, 0, -Z}}, {{X, 0, -Z}, {X, 0, Z}}, {{X, 0, Z}, {-X, 0, Z}}, {{-X, 0, Z}, {-X, 0, -Z}}};
    for (int q = 0; q < 4; q++) {
        bool side = q & 1; V3 a = ws[q].a, b = ws[q].b, d = normalize(b - a), out{d.z, 0, -d.x}, c = (a + b) * .5f; float len = length(b - a), yaw = atan2f(-out.x, -out.z);
        if (side) { float gw = 1.5f, gc = -4.5f; V3 g = c + V3{0, 0, gc}; float ga = dot(g - a, d); m.wall(a, a + d * (ga - gw), 2.7f, .5f, 1.15f, .54f, 0, false); m.wall(a + d * (ga + gw), b, 2.7f, .5f, 1.15f, .54f, 0, false); m.gate(g + out * .05f, yaw, 2.2f, 2.5f); }
        else if (q == 0) { m.wall(a, c - d * 1.6f, 8.6f, .5f, 1.15f, .54f, 0, false); m.wall(c + d * 1.6f, b, 8.6f, .5f, 1.15f, .54f, 0, false); m.gate(c + out * .05f, yaw, 2.6f, 2.9f); for (int k = 0; k < 10; k++) m.vis(stone({1.15f * .5f - .01f, .27f, .25f}, .03f, r, .01f), at(c + d * ((k % 3 - 1) * 1.15f) + out * .25f + UP * (3.6f + .54f * (k / 3) + .27f), yaw)); }
        else { m.wall(a, c - d * 3.1f, 8.6f, .5f, 1.15f, .54f, 0, false); m.wall(c + d * 3.1f, b, 8.6f, .5f, 1.15f, .54f, 0, false); m.wall(c - d * 3.1f, c + d * 3.1f, 4.f, .5f, 1.15f, .54f, 0, false); }
        if (side) { int n = 6; for (int k = 0; k < n; k++) { V3 p = a + d * (len * (k + .5f) / n) + out * .1f; m.vis(arch(1.35f, 2.6f, .5f, .45f, true, r.next()), p + UP * 2.7f, yaw); m.vis(cyl(.05f, 2.8f, 7.2f, 6, SURF_STONE), p + out * .1f); m.vis(box({1.35f, .06f, .1f}, .02f, SURF_STONE), p + UP * 5.1f + out * .1f, yaw); V3 q2 = a + d * (len * k / n) + out * .1f; if (k) { m.vis(box({.42f, 4.f, .3f}, .05f, SURF_STONE, 120), q2 + UP * 6.6f, yaw); m.vis(banner(.95f, 2.6f, (k + seed) % 4, seed + k + q), q2 - out * .42f + UP * 6.9f, yaw); } } m.vis(beam(a + UP * 10.1f + out * .2f, b + UP * 10.1f + out * .2f, .6f, .5f, SURF_STONE)); }
        m.colBox(at(c + out * .5f + UP * 3, yaw), {len * .5f + .6f, 3.5f, .5f});
    }
    {   // rose window behind the throne
        V3 c{0, 7.0f, Z + .2f}; const float R = 2.55f; for (int k = 0; k < 20; k++) { float a0 = 2 * PI * k / 20 + .01f, a1 = 2 * PI * (k + 1) / 20 - .01f, o = R + .6f; m.vis(extrude({{cosf(a0) * R, sinf(a0) * R}, {cosf(a0) * o, sinf(a0) * o}, {cosf(a1) * o, sinf(a1) * o}, {cosf(a1) * R, sinf(a1) * R}}, -.32f, .32f, .04f, SURF_STONE, 20, (uint8_t)r.range(110, 145)), c); }
        auto ring = [&](V3 o, float q, float t, int n) { std::vector<V3> p; for (int k = 0; k < n; k++) p.push_back(o + V3{cosf(2 * PI * k / n) * q, sinf(2 * PI * k / n) * q, 0}); m.vis(tube(p, t, 6, SURF_STONE, true)); };
        ring(c, .62f, .09f, 16); for (int k = 0; k < 12; k++) { float a = k * PI / 6; V3 d{cosf(a), sinf(a), 0}; m.vis(tube({c + d * .62f, c + d * 1.75f}, .06f, 5, SURF_STONE)); if (k % 2 == 0) ring(c + V3{cosf(a + PI / 12) * 2.08f, sinf(a + PI / 12) * 2.08f, 0}, .44f, .055f, 12); else ring(c + V3{cosf(a + PI / 12) * 2.08f, sinf(a + PI / 12) * 2.08f, 0}, .44f, .055f, 12); }
        for (float s : {-1.f, 1.f}) for (float y : {0.f, 1.f}) m.vis(box({.34f, .6f, .3f}, .05f, SURF_STONE), c + V3{s * 2.85f, (y - .5f) * 5.2f, 0});
        m.sun({0, .17f, 1}, 60, 5.2f, 36, true);
    }
    {   // the throne: slab, skull arms, a fan of the swords of dead claimants
        V3 t{0, .8f, 12.6f}; m.vis(box({1.05f, .14f, .95f}, .05f, SURF_STONE, 105), t + UP * .14f); m.vis(box({.62f, .28f, .5f}, .05f, SURF_STONE, 125), t + V3{0, .54f, .1f}); m.vis(box({.6f, .06f, .5f}, .04f, SURF_CLOTH, 60), t + V3{0, .86f, .06f}); m.vis(extrude({{-.62f, 0}, {.62f, 0}, {.7f, 1.9f}, {.34f, 2.25f}, {0, 2.75f}, {-.34f, 2.25f}, {-.7f, 1.9f}}, -.12f, .12f, .05f, SURF_STONE, 20, 125), t + V3{0, .3f, .58f}); m.vis(skull(.42f, 14), t + V3{0, 2.35f, .42f}, PI);
        for (float s : {-1.f, 1.f}) { m.vis(box({.13f, .3f, .46f}, .04f, SURF_STONE, 135), t + V3{s * .7f, .92f, .08f}); m.vis(skull(.27f, 12), t + V3{s * .7f, 1.3f, -.36f}, PI); }
        for (int k = 0; k < 11; k++) { float a = (k - 5) * .26f, l = 2.7f + .35f * (k & 1); CpuMesh s = extrude({{-.06f, 0}, {.06f, 0}, {.045f, l - .25f}, {0, l}, {-.045f, l - .25f}}, -.014f, .014f, .012f, SURF_METAL, 12, 150); m.vis(s, {t + V3{sinf(a) * -.3f, 1.4f, .85f + .02f * (k & 1)}, quatAxis({0, 0, 1}, a)}); }
        m.colBox(at(t + V3{0, 1.3f, .3f}), {.95f, 1.6f, .7f}); m.block(0, 12.6f, 1.4f); for (float s : {-1.f, 1.f}) { V3 c = t + V3{s * 3.2f, 0, .3f}; m.vis(statue(1, 3.4f, false, seed + (s > 0)), c, PI); m.colBox(at(c + UP * 1.7f), {.48f, 1.7f, .48f}); }
    }
    // nave: two rows of columns carrying pointed ribs
    const float CZ[5] = {-11.2f, -6.7f, -2.2f, 2.3f, 6.8f}; int broken = r.i(10);
    for (int k = 0; k < 5; k++) { for (float s : {-1.f, 1.f}) { V3 c{s * 6.1f, 0, CZ[k]}; bool brk = broken == k * 2 + (s > 0); m.vis(column(.46f, 6.2f, true, brk ? 2.6f : 0.f, r.next()), c); m.colCyl(c, .47f, brk ? 2.6f : 6.2f); m.colBox(at(c + UP * .12f), {.64f, .12f, .64f}); m.block(c.x, c.z, .8f); if (brk) { m.prop(PROP_COLUMN, c + V3{s * -1.3f, .38f, 1.1f}, .5f, 1.15f); m.block(c.x - s * 1.3f, c.z + 1.1f, .6f); } } if (k != broken / 2) m.vis(arch(5.75f, .0f, .6f, .6f, true, r.next()), V3{0, 6.1f, CZ[k]}); }
    for (int k = 0; k < 2; k++) {   // chandeliers: wheel, candles, chains
        V3 c{0, 5.4f, k ? 4.5f : -4.5f}; m.vis(wheel(1.15f, 6), {c, quatAxis({1, 0, 0}, PI / 2)}); for (int q = 0; q < 10; q++) m.vis(candle(.22f), c + polar(q * .628f, 1.08f, .05f)); for (int q = 0; q < 3; q++) m.vis(chain(c + polar(q * 2.09f, 1.0f, .05f), c + UP * 2.2f, .18f, .015f)); m.vis(chain(c + UP * 2.2f, c + UP * 7.5f, .22f, .018f));
    }
    m.ground(18, 90, -1, SURF_CLOTH, 120); m.mountains(90, 10, 26, 115);

    m.players(-10.6f, 1.4f); for (float s : {-1.f, 1.f}) for (float z : {-5.6f, -4.f, -2.6f}) m.enemy(s * 9.3f, z); for (float x : {-3.f, 0.f, 3.f}) m.enemy(x, 9.95f + (x == 0 ? .0f : .9f));
    m.block(0, 0, 2.6f);
    for (int k = 0; k < 2; k++) { float z = k ? 4.55f : -4.45f; V3 p{0, PENDULUM_LEN + .42f, z}; m.prop(PROP_PENDULUM, p, 0, 1, k * 1.5f + r.f()); m.vis(beam({-6.1f, p.y + .05f, z}, {6.1f, p.y + .05f, z}, .24f, .26f)); for (float s : {-1.f, 1.f}) { m.vis(beam({s * 6.1f, p.y + .05f, z - 2.2f}, {s * 6.1f, p.y + .05f, z + 2.2f}, .22f, .24f)); m.vis(box({.1f, .26f, .05f}, .02f, SURF_METAL, 100), p + V3{0, .02f, s * .26f}); } m.vis(box({4.9f, .003f, .05f}, 0, SURF_STONE, 5), {0, .004f, z}); for (float x = -4.5f; x < 4.6f; x += 1) m.block(x, z, .3f); }
    for (int k = 0; k < 4; k++) { float s = k & 1 ? 1.f : -1.f; m.prop(PROP_SPIKES, {s * 8.4f, 0, k < 2 ? .3f : 4.6f}, 0, 1, k * .8f); m.block(s * 8.4f, k < 2 ? .3f : 4.6f, .8f); }
    V3 p; for (int k = 0; k < 4; k++) { float s = k & 1 ? 1.f : -1.f, z = k < 2 ? -9.3f : 7.4f; V3 c{s * 9.5f, 0, z}; m.vis(statue((k + seed) % 3, 3.4f, r.chance(.25f), r.next()), c, s > 0 ? -PI / 2 : PI / 2); m.colBox(at(c + UP * 1.7f), {.48f, 1.7f, .48f}); m.block(c.x, c.z, .8f); }
    for (int k = 0; k < 4; k++) { float s = k & 1 ? 1.f : -1.f; m.prop(PROP_BRAZIER, {s * 3.9f, 0, k < 2 ? -8.4f : 7.9f}); m.block(s * 3.9f, k < 2 ? -8.4f : 7.9f, .5f); }
    if (m.spot(.5f, 5, 10, p)) m.prop(PROP_STATUE_HEAD, p + UP * .45f, r.f() * 6, 1.05f); barrels(m, 1, 1, 6.8f, 10); return m.finish();
}

// ------------------------------------------------------------------------------------------------ 6 Isen
std::shared_ptr<const ArenaDef> arenaIsen(uint16_t id, uint32_t seed) {
    const float R = 14.5f; ArenaMaker m(id, seed, "Isen", 13, {-.72f, -.42f, -.5f}, 1); Rng& r = m.r;
    m.floorDisc(R + 1.2f, 0, SURF_BONE, 12, 150);
    // cracks: dark forked slits, flush with the ice
    for (int k = 0; k < 15; k++) { V3 p = polar(r.range(0, 6.28f), r.range(1, 11)); float a = r.range(0, 6.28f); for (int q = 0; q < 9; q++) { float l = r.range(.5f, 1.2f), w = .045f * (1 - q / 10.f) + .008f; V3 n = p + yawForward(a) * l; if (hypotf(n.x, n.z) > R) break; Soup s; V3 o = yawRight(a) * w; V3 y{0, .003f, 0}; s.quad(p + o + y, n + o * .8f + y, n - o * .8f + y, p - o + y, SURF_STONE, 14); CpuMesh c = s.done(5, false); if (c.v[0].n.y < 0) for (size_t t = 0; t < c.i.size(); t += 3) std::swap(c.i[t + 1], c.i[t + 2]); for (auto& v : c.v) v.n = UP; m.vis(c); p = n; a += r.range(-.75f, .75f); } }
    // raised floes: walkable steps
    V3 p;
    auto floe = [&](V3 c, float rad, float h) { std::vector<V2> q; int n = 7 + r.i(3); for (int k = 0; k < n; k++) { float a = 2 * PI * k / n, d = rad * r.range(.78f, 1.08f); q.push_back({cosf(a) * d, sinf(a) * d}); } CpuMesh f = extrude(q, -.3f, h, .05f, SURF_BONE, 20, 145); f = moved(f, {c, quatAxis({1, 0, 0}, -PI / 2)}); m.vis(f); m.floors.push_back({ArenaCollider::MESH, {}, {}, std::make_shared<CpuMesh>(f)}); };
    m.players(-8.2f); for (float g : {.0f, 1.35f, -1.35f}) for (float s : {-.16f, 0.f, .16f}) { V3 e = polar(g + s, 11.6f); m.enemy(e.x, e.z); }
    m.block(0, 0, 2.2f);
    // the wreck: a longship that nearly made it
    float wa = r.chance(.5f) ? .72f : -.72f; V3 wc = polar(wa, 8.2f); float wy = wa + PI / 2 + r.range(-.25f, .25f);
    { CpuMesh s; const float L = 3.6f; auto hull = [&](float u, float v, float q) { float w = 1.05f * powf(std::max(0.f, 1 - u * u), .65f) + .02f, y = -.55f + 1.25f * powf(fabsf(u), 3.2f); return V3{q * w * sinf(v * 1.45f), y + 1.25f * (1 - cosf(v * 1.45f)) + .05f, u * L}; };
      for (float q : {-1.f, 1.f}) for (int row = 0; row < 5; row++) for (int k = 0; k < 8; k++) { float u0 = -1 + .25f * k, u1 = u0 + .245f, v0 = .22f + row * .165f, v1 = v0 + .175f; if (q > 0 && row > 2 && r.chance(.5f)) continue; if (r.chance(.1f)) continue; V3 a = hull(u0, v0, q), b = hull(u1, v0, q), c = hull(u1, v1, q), d = hull(u0, v1, q), n = normalize(cross(b - a, d - a)) * .025f; Soup t; t.loft({{a - n, b - n, c - n, d - n}, {a + n, b + n, c + n, d + n}}, SURF_WOOD, (uint8_t)r.range(80, 125)); s.append(t.done(15)); }
      for (int k = -3; k <= 3; k++) for (float q : {-1.f, 1.f}) { std::vector<V3> path; for (int j = 0; j <= 5; j++) path.push_back(hull(k * .24f, .1f + j * .2f, q * .96f)); if (r.chance(.85f)) s.append(tube(path, {.05f, .05f, .05f, .045f, .04f, .035f}, 5, SURF_WOOD, false, 40, 100)); }
      for (float e : {-1.f, 1.f}) { s.append(tube(bezier({0, .55f, e * L * .96f}, {0, 1.3f, e * L * 1.12f}, {0, 2.2f, e * L * 1.1f}, {0, 2.5f, e * L * 1.22f}, 7), {.12f, .12f, .11f, .10f, .09f, .09f, .08f, .07f}, 7, SURF_WOOD, false, 35, 90)); if (e > 0) { V3 h{0, 2.52f, L * 1.27f}; s.append(ball({.12f, .13f, .22f}, 8, 6, SURF_WOOD, 100), at(h)); s.append(tube({h + V3{0, .02f, .1f}, h + V3{0, .06f, .32f}, h + V3{0, .02f, .46f}}, {.10f, .08f, .04f}, 6, SURF_WOOD, false, 100)); s.append(tube({h + V3{0, -.06f, .1f}, h + V3{0, -.14f, .28f}, h + V3{0, -.12f, .38f}}, {.06f, .04f, .02f}, 5, SURF_WOOD, false, 80)); for (float q : {-1.f, 1.f}) { s.append(ball({.03f, .035f, .03f}, 6, 4, SURF_BONE, 190), at(h + V3{q * .1f, .05f, .08f})); s.append(tube(bezier(h + V3{q * .06f, .1f, -.05f}, h + V3{q * .12f, .25f, -.12f}, h + V3{q * .1f, .3f, -.3f}, h + V3{q * .05f, .22f, -.4f}, 4), {.035f, .03f, .025f, .015f, .003f}, 5, SURF_WOOD)); } } }
      s.append(tube({{0, 0, .2f}, {.35f, 2.4f, .1f}, {.8f, 4.6f, -.1f}}, {.11f, .09f, .06f}, 7, SURF_WOOD, false, 95)); s.append(tube({{-.75f, 3.6f, .5f}, {2.0f, 3.2f, -.6f}}, .05f, 6, SURF_WOOD)); s.append(moved(banner(2.3f, 1.5f, 3, 4), {{.65f, 3.35f, -.05f}, QuaternionMultiply(quatYaw(.38f), quatAxis({0, 0, 1}, -.14f))}));
      Quaternion tilt = QuaternionMultiply(quatYaw(wy), quatAxis({0, 0, 1}, .22f)); m.vis(s, Xform{wc, tilt}); for (float e : {-.95f, .95f}) m.colBox(at(wc + yawForward(wy) * e + UP * .45f, wy), {.95f, .75f, .95f}); for (float e : {-1.f, 1.f}) m.colBox(at(wc + yawForward(wy) * (e * 2.7f) + UP * .6f, wy), {.42f, .95f, .95f}); for (int k = -2; k <= 2; k++) { V3 b = wc + yawForward(wy) * (k * 1.6f); m.block(b.x, b.z, 1.15f); } }
    {   // whale ribs you can fight between
        float a = (wa > 0 ? -1.f : 1.f) * 1.95f + r.range(-.15f, .15f); V3 c = polar(a, 7.6f), f = yawForward(a + PI / 2), s = yawRight(a + PI / 2); for (int k = -2; k <= 2; k++) { V3 b = c + f * (k * 1.15f); m.vis(ball({.2f, .17f, .24f}, 7, 5, SURF_BONE, 130), b + UP * .05f, a + PI / 2); for (float q : {-1.f, 1.f}) { if (k == 1 && q > 0) continue; float w = 1.35f - .12f * k * k; V3 e = b + s * (q * w); m.vis(tube(bezier(e - UP * .1f, e + s * (q * .35f) + UP * 1.2f, e + s * (q * .1f) + UP * 2.2f, e - s * (q * .75f) + UP * 2.75f, 7), {.10f, .10f, .095f, .09f, .08f, .065f, .045f, .01f}, 6, SURF_BONE)); m.colCyl(e, .13f, 1.8f); m.block(e.x, e.z, .25f); } }
    }
    for (int k = 0; k < 4; k++) if (m.spot(1.5f, 3.5f, 10.5f, p)) floe(p, r.range(1.2f, 1.7f), r.range(.16f, .32f));
    // pressure ridge
    for (int k = 0; k < 54; k++) { float t = 2 * PI * k / 54; for (int q = 0; q < 2; q++) { float h = r.range(.9f, 2.6f) * (q ? 1.5f : 1); CpuMesh c = rock({r.range(.55f, .95f), h, r.range(.35f, .6f)}, 1, r, .42f, SURF_BONE); m.vis(c, {polar(t + r.range(-.05f, .05f), R + .55f + q * 1.1f, h * .3f), QuaternionMultiply(quatYaw(t), QuaternionMultiply(quatAxis({1, 0, 0}, r.range(-.1f, .5f)), quatAxis({0, 0, 1}, r.range(-.45f, .45f))))}); } }
    for (int k = 0; k < 36; k++) { float t = (k + .5f) * 2 * PI / 36; m.colBox(at(polar(t, R + .55f, 2.5f), t), {(R + 1) * tanf(PI / 36), 3.5f, .5f}); }
    for (int k = 0; k < 14; k++) { float t = r.range(0, 6.28f), h = r.range(2.5f, 6); m.vis(cone({0, -.3f, 0}, {r.range(-.5f, .5f), h, r.range(-.5f, .5f)}, h * .14f, 5, SURF_BONE, 12, 160), polar(t, R + r.range(1.6f, 3))); }
    // stockfish racks just behind the ridge, and those who waited too long
    for (int k = 0; k < 3; k++) {
        float a = wa + PI * .5f + k * 1.45f; V3 c = polar(a, R + 4.6f), s = yawRight(a), f = yawForward(a); for (float e : {-1.f, 0.f, 1.f}) for (float q : {-1.f, 1.f}) m.vis(beam(c + s * (e * 2.6f) + f * (q * 1.5f) - UP * .3f, c + s * (e * 2.6f) - f * (q * .25f) + UP * 4.6f, .13f, .13f));
        for (float h : {2.4f, 3.3f, 4.2f}) for (float q : {-1.f, 1.f}) { float o = q * 1.45f * (1 - h / 4.9f); m.vis(beam(c + s * -2.9f + f * o + UP * h, c + s * 2.9f + f * o + UP * h, .08f, .08f)); for (int j = 0; j < 13; j++) if (r.chance(.8f)) m.vis(lathe({{.0f, -.72f}, {.13f, -.70f}, {.03f, -.55f}, {.085f, -.28f}, {.05f, -.05f}, {0, 0}}, 5, SURF_LEATHER, 30, r.f(), 1, .4f, (uint8_t)r.range(80, 140)), c + s * (-2.6f + j * .43f) + f * o + UP * (h - .02f), a + r.range(-.4f, .4f)); }
    }
    for (int k = 0; k < 5; k++) { float a = r.range(0, 6.28f); if (fabsf(wrapAngle(a - PI)) < .5f) continue; V3 c = polar(a, R - .55f); CpuMesh fz = statue(1, 3.f, r.chance(.3f), r.next()); m.vis(fz, {c - UP * 1.1f, QuaternionMultiply(quatYaw(a + PI), quatAxis({1, 0, 0}, -.12f))}); CpuMesh ice = rock({.75f, .8f, .55f}, 1, r, .4f, SURF_BONE); m.vis(ice, c + UP * .15f, a); m.colCyl(c, .5f, 2); m.block(c.x, c.z, .6f); }
    m.ground(R, 98, -.15f, SURF_BONE, 145); m.mountains(104, 20, 50, 132); m.sun({.45f, .3f, .62f}, 150, 9, 24, false); m.castle({62, -2, 58}, -2.3f, .9f); for (int k = 0; k < 16; k++) { float h = r.range(1, 5); m.vis(rock({h * 1.6f, h, h}, 1, r, .4f, SURF_BONE), polar(r.range(0, 6.28f), r.range(24, 70), -.2f), r.range(0, 6)); }
    for (int k = 0; k < 3; k++) if (m.spot(.5f, 5.5f, 11.8f, p)) {   // rune stones with a serpent band
        float y = r.range(0, 6), h = r.range(1.5f, 2.2f); CpuMesh s = extrude({{-.45f, -.3f}, {.45f, -.3f}, {.5f, h * .5f}, {.32f, h * .9f}, {-.05f, h}, {-.42f, h * .82f}, {-.52f, h * .4f}}, -.14f, .14f, .05f, SURF_STONE, 20, 118); std::vector<V3> b; for (int j = 0; j <= 14; j++) { float a = -2.4f + j * .345f; b.push_back({sinf(a) * .3f, h * .5f - cosf(a) * h * .34f * -1, .145f}); } s.append(tube(b, .028f, 4, SURF_STONE, false, 25)); for (int j = 0; j < 6; j++) { s.append(box({.008f, .07f, .01f}, 0, SURF_STONE, 15), at({-.12f + (j % 3) * .11f, h * (.38f + .2f * (j / 3)), .142f})); s.append(box({.03f, .008f, .01f}, 0, SURF_STONE, 15), {{-.10f + (j % 3) * .11f, h * (.39f + .2f * (j / 3)), .142f}, quatAxis({0, 0, 1}, j & 1 ? .7f : -.7f)}); }
        m.vis(s, p, y); m.colBox(at(p + UP * (h * .45f), y), {.47f, h * .5f, .14f});
    }
    for (int k = 0; k < 2; k++) if (m.spot(.45f, 6, 12, p)) m.prop(PROP_BRAZIER, p); if (m.spot(.5f, 6, 12, p)) m.prop(PROP_STATUE_HEAD, p + UP * .45f, r.f() * 6); barrels(m, 3, 1, 6, 12); return m.finish();
}

// ------------------------------------------------------------------------------------------------ 7 Beinhuset
std::shared_ptr<const ArenaDef> arenaBeinhuset(uint16_t id, uint32_t seed) {
    const float R = 12; ArenaMaker m(id, seed, "Beinhuset", 11.5f, {-.3f, -.86f, .4f}, 4); Rng& r = m.r;
    m.floorTilesRound(0, 1.9f, 0, 1.9f, false); m.floorTilesRound(1.9f, R + .6f, 0, 1.2f, true);
    // bone mosaic in the floor: a big flush skull made of slabs
    for (int k = 0; k < 24; k++) { float a = 2 * PI * k / 24; m.vis(box({.2f, .003f, .045f}, 0, SURF_BONE, 150), polar(a, 3.1f, .003f), a + (k & 1 ? .5f : -.5f)); m.vis(box({.36f, .003f, .03f}, 0, SURF_BONE, 150), polar(a, 3.4f, .003f), a); }
    std::vector<ArenaMaker::Gap> gaps; const float G[4] = {0, PI / 2, PI, -PI / 2}; for (float g : G) gaps.push_back({g, 1.5f / R});
    m.roundWall(R, .8f, 1.0f, .45f, [&](float) { return .95f; }, gaps); for (float g : G) m.gate(polar(g, R + .05f), g + PI, 2.2f, 2.5f);
    // wall of the dead: rows of skulls between layers of long bones
    CpuMesh sk[3] = {skull(.42f, 4), skull(.44f, 4), skull(.40f, 4)}; CpuMesh lb = tube({{-.3f, 0, 0}, {-.24f, 0, 0}, {.24f, 0, 0}, {.3f, 0, 0}}, {.075f, .042f, .042f, .075f}, 5, SURF_BONE, false, 35, 140), knob = ball({.08f, .08f, .06f}, 6, 3, SURF_BONE, 150);
    { Soup s; const int N = 48; for (int k = 0; k < N; k++) { float a = 2 * PI * k / N, b = 2 * PI * (k + 1) / N; bool gap = false; for (float g : G) gap |= fabsf(wrapAngle((a + b) * .5f - g)) < 1.6f / R; s.quad(polar(b, R + .3f, gap ? 2.9f : .9f), polar(a, R + .3f, gap ? 2.9f : .9f), polar(a, R + .3f, 5.1f), polar(b, R + .3f, 5.1f), SURF_STONE, 28); } m.vis(s.done(20, false)); }
    float y = 1.12f; for (int row = 0; row < 5; row++) {
        int n = (int)(2 * PI * R / .54f); for (int k = 0; k < n; k++) { float t = (k + (row & 1 ? .5f : 0)) * 2 * PI / n; bool gap = false; for (float g : G) gap |= fabsf(wrapAngle(t - g)) < (y < 3.1f ? 1.75f : 0) / R; for (int q = 0; q < 6; q++) gap |= row < 5 && fabsf(wrapAngle(t - (q * PI / 3 + PI / 6))) < .62f / R; if (gap) continue; if (r.chance(.05f)) continue; CpuMesh c = sk[r.i(3)]; tint(c, r.range(.72f, 1.12f)); m.vis(c, {polar(t, R + .16f + r.range(-.03f, .03f), y), QuaternionMultiply(quatYaw(t + PI + r.range(-.25f, .25f)), quatAxis({0, 0, 1}, r.range(-.14f, .14f)))}); }
        y += .30f; int n2 = (int)(2 * PI * R / .46f); for (int k = 0; k < n2; k++) { float t = (k + r.range(-.1f, .1f)) * 2 * PI / n2; bool gap = false; for (float g : G) gap |= fabsf(wrapAngle(t - g)) < (y < 3.1f ? 1.7f : 0) / R; if (gap) continue; m.vis(knob, polar(t, R + .12f, y), t); } y += .42f;
    }
    // six piers with vault ribs meeting over the middle
    for (int k = 0; k < 6; k++) {
        float a = k * PI / 3 + PI / 6; V3 c = polar(a, R - .15f); m.vis(column(.34f, 4.6f, true, 0, r.next()), c, a); m.colCyl(c, .36f, 4.6f); m.block(c.x, c.z, .5f); auto rib = bezier(polar(a, R - .15f, 4.6f), polar(a, R - .6f, 7.2f), polar(a, 5.5f, 9), polar(a, 1.1f, 9.3f), 10); m.vis(tube(rib, .2f, 4, SURF_STONE, false)); for (int q = 1; q < 9; q += 1) m.vis(sk[q % 3], {rib[q] - UP * .2f, QuaternionMultiply(quatYaw(a + PI), quatAxis({1, 0, 0}, .5f + q * .08f))}); m.vis(candle(.3f), polar(a, R - .75f, .0f)); for (int q = 0; q < 4; q++) m.vis(candle(r.range(.12f, .32f)), polar(a + r.range(-.07f, .07f), R - r.range(.62f, .95f)));
    }
    { std::vector<V3> c; for (int k = 0; k < 14; k++) c.push_back(polar(k * PI / 7, 1.1f, 9.3f)); m.vis(tube(c, .24f, 6, SURF_STONE, true)); }
    {   // bone chandelier
        V3 c{0, 5.2f, 0}; m.vis(chain(c + UP * .8f, c + UP * 5, .24f, .02f)); for (int ring = 0; ring < 2; ring++) { float q = ring ? .75f : 1.45f, h = ring ? .55f : 0; int n = ring ? 7 : 12; for (int k = 0; k < n; k++) { float a = 2 * PI * k / n; m.vis(lb, {c + polar(a, q, h), quatYaw(a)}); m.vis(skull(.3f, 7), c + polar(a, q + .06f, h + .2f), a); if (k % 2) m.vis(candle(.2f), c + polar(a, q, h + .36f)); if (!ring) m.vis(moved(lb, {{0, 0, 0}, quatAxis({0, 0, 1}, PI / 2)}), {c + polar(a, q, -.35f), {0, 0, 0, 1}}); } for (int k = 0; k < 4; k++) m.vis(chain(c + polar(k * PI / 2, q, h), c + UP * 1.5f, .16f, .012f)); }
    }
    m.ground(R + 1, 60, -1.5f, SURF_STONE, 60); m.mountains(70, 12, 30, 95); m.sun({.25f, .75f, -.35f}, 150, 9, 22, false);

    m.players(-7.6f); for (float g : {0.f, PI / 2, -PI / 2}) for (float s : {-.15f, 0.f, .15f}) { V3 e = polar(g + s, 10.4f); m.enemy(e.x, e.z); } m.block(0, 0, 2.4f);
    V3 p; int n = 3 + r.i(2); for (int k = 0; k < n; k++) if (m.spot(1.15f, 4.2f, 9.2f, p)) {   // sarcophagi, some with their lids pushed aside
        float yw = r.range(0, PI); bool open = r.chance(.5f); m.vis(box({.62f, .08f, 1.2f}, .03f, SURF_STONE, 110), p + UP * .08f, yw); m.vis(box({.52f, .26f, 1.08f}, .04f, SURF_STONE, 128), p + UP * .42f, yw); for (float s : {-1.f, 1.f}) for (int q = 0; q < 3; q++) m.vis(sk[q], at(p + UP * .42f, yw).mul(at({s * .5f, 0, -.62f + q * .62f}, s * PI / 2)));
        Xform lid = at(p + UP * .75f, yw).mul(at({open ? .2f : 0, 0, open ? -.12f : 0}, open ? .22f : 0)); m.vis(box({.58f, .075f, 1.15f}, .03f, SURF_STONE, 142), lid); CpuMesh e; e.append(ball({.12f, .08f, .15f}, 8, 5, SURF_STONE, 150), at({0, .1f, .82f})); e.append(lathe({{.26f, 0}, {.22f, .5f}, {.2f, 1.1f}, {.26f, 1.4f}, {.1f, 1.5f}}, 8, SURF_STONE, 35, 0, 1, .4f, 140), {{0, .07f, -.82f}, quatAxis({1, 0, 0}, PI / 2)}); e.append(box({.025f, .02f, .5f}, .01f, SURF_STONE, 160), at({0, .2f, .05f})); e.append(box({.12f, .02f, .025f}, .01f, SURF_STONE, 160), at({0, .2f, .38f})); m.vis(e, lid); m.colBox(at(p + UP * .42f, yw), {.6f, .42f, 1.18f}); m.block(p.x + sinf(yw) * .7f, p.z + cosf(yw) * .7f, .7f); m.block(p.x - sinf(yw) * .7f, p.z - cosf(yw) * .7f, .7f);
    }
    if (m.spot(.6f, 4, 9, p)) {   // a pillar of skulls
        CpuMesh s; for (int l = 0; l < 7; l++) for (int k = 0; k < 7; k++) { float a = 2 * PI * (k + (l & 1) * .5f) / 7; s.append(sk[(k + l) % 3], at(polar(a, .36f - .012f * l, .18f + l * .32f), a)); } s.append(cyl(.34f, 0, 2.3f, 9, SURF_STONE, .02f, 40)); s.append(box({.5f, .08f, .5f}, .03f, SURF_STONE, 140), at({0, 2.42f, 0})); for (int k = 0; k < 5; k++) s.append(candle(r.range(.15f, .3f)), at(polar(k * 1.26f, .28f, 2.5f))); m.vis(s, p); m.colCyl(p, .5f, 2.5f);
    }
    for (int k = 0; k < 2; k++) if (m.spot(.8f, 4.5f, 9.4f, p)) m.prop(PROP_SPIKES, p, r.f() * PI, 1, k * 1.9f); for (int k = 0; k < 3; k++) if (m.spot(.45f, 5, 9.6f, p)) m.prop(PROP_BRAZIER, p); if (m.spot(.6f, 5, 9.6f, p)) m.prop(PROP_CAGE, p + UP * .62f, r.f()); barrels(m, 2, 1, 5, 9.8f);
    return m.finish();
}
