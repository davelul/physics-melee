#include "world/arena_kit.h"
#include <tuple>
using namespace mk;
namespace {
float lf(float a, float b, float t) { return a + (b - a) * t; }
V3 polar(float ang, float r, float y = 0) { return {sinf(ang) * r, y, cosf(ang) * r}; }
void chevalDeFrise(ArenaMaker& m, V3 p, float yaw) {   // log with sharpened stakes through it
    CpuMesh c = beam({-1.05f, .5f, 0}, {1.05f, .5f, 0}, .2f, .2f);
    for (int k = 0; k < 7; k++) for (float s : {-1.f, 1.f}) {
        float x = -.9f + k * .3f; V3 d = normalize({0, s * .75f, 1}); c.append(lathe({{.035f, -.62f}, {.038f, .5f}, {0, .72f}}, 5, SURF_WOOD, 30, 0, 1, 1, 135), {{x + s * .04f, .5f, 0}, quatTo(k & 1 ? d : V3{0, d.y, -d.z})});
    }
    m.vis(c, p, yaw); m.colBox(at(p + V3{0, .45f, 0}, yaw), {1.05f, .45f, .3f});
}
void barrels(ArenaMaker& m, int n, int boom, float minR, float maxR) {
    V3 p; for (int k = 0; k < n + boom; k++) if (m.spot(.4f, minR, maxR, p)) m.prop(k < n ? PROP_BARREL : PROP_EXPLOSIVE, p + V3{0, .46f, 0}, m.r.range(0, 6));
}
}  // namespace

// ------------------------------------------------------------------------------------------------ 0 Gropa
std::shared_ptr<const ArenaDef> arenaGropa(uint16_t id, uint32_t seed) {
    const float R = 12.5f, WH = 2.6f; ArenaMaker m(id, seed, "Gropa", 12, {-.62f, -.62f, .48f}, 0); Rng& r = m.r;
    m.floorDisc(R + .6f, 0, SURF_CLOTH, 11, 150);
    m.floorTilesRound(4.6f, 5.5f, .002f, .9f, false); m.floorTilesRound(R - 1.f, R + .3f, .002f, 1.1f, false);
    {   // the drain in the middle: everything ends up here
        m.vis(moved(lathe({{1.5f, -.02f}, {1.55f, .004f}, {1.18f, .006f}, {1.16f, -.02f}}, 28, SURF_STONE, 20, 0, 1, 1, 150), {}));
        Soup s; for (int k = 0; k < 28; k++) { float a = 2 * PI * k / 28, b = 2 * PI * (k + 1) / 28; s.tri({0, .001f, 0}, polar(a, 1.18f, .001f), polar(b, 1.18f, .001f), SURF_STONE, 3); } m.vis(s.done(5, false));
        for (int k = -4; k <= 4; k++) { float x = k * .25f, l = sqrtf(1.36f - x * x); m.vis(box({.035f, .003f, l}, 0, SURF_METAL, 120), {x, .003f, 0}); }
        for (int k = 0; k < 8; k++) { float a = k * PI / 4 + .2f; for (int j = 0; j < 4; j++) m.vis(box({.05f, .0025f, .34f}, 0, SURF_STONE, 45), polar(a, 1.9f + j * .72f, .0025f), a); }
    }
    std::vector<ArenaMaker::Gap> gaps; const float G[4] = {0, PI / 2, PI, -PI / 2}; for (float g : G) gaps.push_back({g, 1.55f / R});
    m.roundWall(R, .8f, .95f, .43f, [&](float) { return WH; }, gaps);
    for (float g : G) m.gate(polar(g, R + .05f), g + PI, 2.3f, 2.35f);
    // coping with iron spikes leaning inward
    for (int k = 0; k < 60; k++) { float t = (k + .5f) * 2 * PI / 60; m.vis(stone({.62f, .09f, .5f}, .03f, r, .01f), polar(t, R + .38f, WH + .08f), t); if (k % 2) m.vis(cone({0, 0, 0}, {0, .42f, -.34f}, .035f, 4, SURF_METAL, 20, 110), polar(t, R + .05f, WH + .12f), t); }
    // stands: four tiers of planks on posts, crowd on top
    std::vector<CpuMesh> folk; for (int k = 0; k < 14; k++) folk.push_back(spectator(seed * 3 + k));
    const int SEG = 28;
    for (int t = 0; t < 4; t++) {
        float R0 = R + 1.f + t * 1.25f, y = WH - .35f + t * .8f;
        for (int k = 0; k < SEG; k++) {
            float a = (k + .5f) * 2 * PI / SEG, w = (R0 + 1.2f) * tanf(PI / SEG);
            for (int q = 0; q < 2; q++) m.vis(plank(2 * w - .03f, .55f, .07f, r), polar(a, R0 + .3f + q * .6f, y), a);
            m.vis(box({w, .3f, .03f}, 0, SURF_WOOD, 62), polar(a, R0 + 1.2f, y + .42f), a);
            if (t == 3) m.vis(beam(polar(a + PI / SEG, R0 + 1.2f, -.5f), polar(a + PI / SEG, R0 + 1.2f, y + 2.f), .16f, .16f));
            bool royal = fabsf(wrapAngle(a)) < .36f; if (royal) continue;
            for (int q = 0; q < 2; q++) if (r.chance(.62f)) { float b = a + (q - .5f) * .1f + r.range(-.03f, .03f); m.vis(folk[r.i(14)], polar(b, R0 + .45f, y + .03f), b + PI + r.range(-.3f, .3f)); }
        }
    }
    // rail, pennants and ropes on the rim
    for (int k = 0; k < SEG; k++) {
        float a = (k + 1.f) * 2 * PI / SEG, b = a + 2 * PI / SEG, RR = R + 1.f + 5.f; V3 p = polar(a, RR, 6.2f), q = polar(b, RR, 6.2f); m.vis(beam(p, q, .1f, .12f)); if (k % 4 == 0) { m.vis(beam(p - V3{0, .4f, 0}, p + V3{0, 3.4f, 0}, .11f, .11f)); m.vis(extrude({{.05f, 0}, {1.5f, .36f}, {.05f, .72f}}, -.012f, .012f, 0, SURF_CLOTH, 20, (uint8_t)(k & 4 ? 40 : 150)), p + V3{0, 2.55f, 0}, a + 1.1f); }
    }
    {   // the box for people with clean hands
        V3 c = polar(0, R + 1.5f, 3.4f); m.vis(box({2.6f, .12f, 1.5f}, .04f, SURF_WOOD, 90), c + V3{0, 0, 1.1f}); m.vis(box({2.6f, .42f, .07f}, .03f, SURF_WOOD, 75), c + V3{0, .5f, -.3f});
        for (float s : {-1.f, 1.f}) { for (float z : {-.2f, 2.3f}) m.vis(beam(c + V3{s * 2.4f, 0, z}, c + V3{s * 2.4f, 2.9f, z}, .16f, .16f)); m.vis(banner(.9f, 1.9f, s > 0 ? 0 : 2, seed + 5), c + V3{s * 1.65f, .85f, -.42f}, PI); }
        m.vis(extrude({{-3, 0}, {3, 0}, {0, 1.5f}}, -.6f, 2.7f, .05f, SURF_WOOD, 20, 70), c + V3{0, 2.9f, 0}); m.vis(extrude({{-3, 0}, {3, 0}, {2.6f, -.4f}, {2, -.1f}, {1.4f, -.4f}, {.7f, -.1f}, {0, -.4f}, {-.7f, -.1f}, {-1.4f, -.4f}, {-2, -.1f}, {-2.6f, -.4f}}, -.68f, -.62f, .01f, SURF_CLOTH, 20, 150), c + V3{0, 2.95f, 0});
        m.vis(box({.55f, .95f, .1f}, .05f, SURF_GOLD, 120), c + V3{0, 1.05f, 1.6f}); m.vis(box({.5f, .28f, .45f}, .05f, SURF_GOLD, 100), c + V3{0, .4f, 1.1f}); m.vis(spectator(9), c + V3{0, .35f, 1.1f}, PI); for (float s : {-1.f, 1.f}) m.vis(folk[r.i(14)], c + V3{s * 1.3f, .1f, 1.2f}, PI);
    }
    for (int k = 0; k < 8; k++) { float a = k * PI / 4 + PI / 8; m.vis(torch(), polar(a, R - .02f, 1.55f), a + PI); if (k % 2 == 0) { m.vis(banner(.95f, 1.7f, (k / 2 + seed) % 4, seed + k), polar(a + .26f, R - .1f, 2.45f), a + .26f + PI); m.vis(banner(.95f, 1.7f, (k / 2 + seed) % 4, seed + k), polar(a - .26f, R - .1f, 2.45f), a - .26f + PI); } else { m.vis(chain(polar(a + .2f, R - .06f, 2.3f), polar(a + .2f, R - .06f, 1.1f), .16f, .014f)); m.vis(skull(.24f, 8), polar(a + .2f, R - .12f, .95f), a + PI); } }
    m.castle({-52, -4, 72}, 2.5f, 1.25f); m.mountains(105, 10, 34, 118); m.ground(R + 6, 100, -2.5f, SURF_CLOTH, 120); m.sun({.55f, .33f, .62f}, 150, 11, 26, true);

    m.players(-7.5f);
    for (float s : {0.f, -.2f, .2f}) { m.enemy(polar(G[0] + s, 10.3f).x, polar(G[0] + s, 10.3f).z); m.enemy(polar(G[1] + s, 10.3f).x, polar(G[1] + s, 10.3f).z); m.enemy(polar(G[3] + s, 10.3f).x, polar(G[3] + s, 10.3f).z); }
    m.block(0, 0, 2.6f);
    V3 p; int stumps = 2 + r.i(2);
    for (int k = 0; k < stumps; k++) if (m.spot(1.1f, 4, 9, p)) chevalDeFrise(m, p, r.range(0, PI));
    for (int k = 0; k < 2; k++) if (m.spot(.45f, 4, 9, p)) { m.vis(column(.38f, 5, false, r.range(1.3f, 2.4f), r.next()), p, r.f()); m.colCyl(p, .4f, 2.2f); m.colBox(at(p + V3{0, .12f, 0}), {.53f, .12f, .53f}); }
    if (m.spot(.5f, 4, 9, p)) {   // chopping block with a forgotten axe
        m.vis(lathe({{.46f, 0}, {.4f, .12f}, {.38f, .55f}, {.36f, .58f}}, 11, SURF_WOOD, 35), p); m.colCyl(p, .4f, .58f); m.vis(skull(.24f, 9, false), p + V3{.5f, .1f, .25f}, r.range(0, 6));
        CpuMesh ax = extrude({{0, 0}, {.16f, -.06f}, {.26f, -.16f}, {.27f, .14f}, {.14f, .08f}, {0, .09f}}, -.012f, .012f, .01f, SURF_METAL, 15); ax.append(cyl(.02f, -.62f, .12f, 7, SURF_WOOD)); m.vis(ax, {p + V3{-.12f, .74f, 0}, quatAxis({0, 0, 1}, -1.25f)});
    }
    for (int k = 0; k < 2; k++) if (m.spot(.45f, 7, 10.5f, p)) m.prop(PROP_BRAZIER, p);
    for (int k = 0; k < 2; k++) if (m.spot(.8f, 5, 9.5f, p)) m.prop(PROP_SPIKES, p, r.range(0, PI), 1, k * 1.7f);
    barrels(m, 3, 2, 6, 10.6f);
    return m.finish();
}

// ------------------------------------------------------------------------------------------------ 1 Slaktehuset
std::shared_ptr<const ArenaDef> arenaSlaktehuset(uint16_t id, uint32_t seed) {
    const float X = 13, Z = 10.5f, H = 4.6f; ArenaMaker m(id, seed, "Slaktehuset", 10.5f, {.42f, -.8f, .36f}, 4); Rng& r = m.r;
    m.floorTilesRect(-X - .5f, X + .5f, -Z - .5f, Z + .5f, 0, 1.05f);
    // gutters: flush grates over black channels, all running to one drain
    auto gutter = [&](V3 a, V3 b) { V3 d = b - a; float l = length(d), yaw = atan2f(d.x, d.z); m.vis(box({.17f, .002f, l * .5f}, 0, SURF_STONE, 4), (a + b) * .5f + V3{0, .003f, 0}, yaw); int n = (int)(l / .22f); for (int k = 0; k < n; k++) m.vis(box({.17f, .003f, .035f}, 0, SURF_METAL, 110), lerp(a, b, (k + .5f) / n) + V3{0, .004f, 0}, yaw); for (float s : {-1.f, 1.f}) m.vis(box({.025f, .004f, l * .5f}, 0, SURF_METAL, 130), (a + b) * .5f + yawRight(yaw) * (.18f * s) + V3{0, .004f, 0}, yaw); };
    gutter({-X + 1, 0, 0}, {-1, 0, 0}); gutter({1, 0, 0}, {X - 1, 0, 0}); gutter({-6, 0, -Z + 1}, {-6, 0, -.2f}); gutter({6, 0, .2f}, {6, 0, Z - 1});
    m.vis(lathe({{.95f, 0}, {.95f, .008f}, {.74f, .009f}, {.74f, 0}}, 20, SURF_METAL, 20), V3{}); m.vis(lathe({{.76f, 0}, {.76f, .005f}}, 20, SURF_STONE, 20, 0, 1, 1, 3), V3{}); for (int k = 0; k < 6; k++) m.vis(box({.03f, .003f, .74f}, 0, SURF_METAL, 120), V3{0, .007f, 0}, k * PI / 6);
    // walls: stone below, timber frame and plaster above
    struct W { V3 a, b; }; const W ws[4] = {{{-X, 0, -Z}, {X, 0, -Z}}, {{X, 0, -Z}, {X, 0, Z}}, {{X, 0, Z}, {-X, 0, Z}}, {{-X, 0, Z}, {-X, 0, -Z}}};
    for (int q = 0; q < 4; q++) {
        V3 a = ws[q].a, b = ws[q].b, d = normalize(b - a), out{d.z, 0, -d.x}; float len = length(b - a), yaw = atan2f(-out.x, -out.z); bool gable = q & 1;
        // door in the middle of each side
        V3 c = (a + b) * .5f; float dw = 1.55f; m.wall(a, c - d * dw, 1.65f, .5f, 1.05f, .55f, 0, false); m.wall(c + d * dw, b, 1.65f, .5f, 1.05f, .55f, 0, false); m.colBox(at(c + out * .5f + V3{0, 3, 0}, yaw), {len * .5f + .6f, 3.5f, .5f});
        for (float s : {-1.f, 1.f}) { m.vis(beam(c + d * (s * 1.45f) + out * .12f, c + d * (s * 1.45f) + out * .12f + V3{0, 2.9f, 0}, .34f, .3f)); }
        m.vis(beam(c - d * 1.75f + out * .1f + V3{0, 2.95f, 0}, c + d * 1.75f + out * .1f + V3{0, 2.95f, 0}, .36f, .34f));
        for (int k = 0; k < 8; k++) { float x = -1.3f + .37f * (k + .0f) + .01f; m.vis(box({.178f, 1.38f, .05f}, .015f, SURF_WOOD, (uint8_t)r.range(60, 95)), at(c + d * x + out * .2f + V3{0, 1.38f, 0}, yaw)); } for (float y : {.5f, 1.4f, 2.3f}) m.vis(box({1.35f, .07f, .03f}, .01f, SURF_METAL, 110), at(c + out * .13f + V3{0, y, 0}, yaw));
        int n = gable ? 7 : 9;
        for (int k = 0; k < n; k++) {
            float u0 = len * k / n, u1 = len * (k + 1) / n; V3 p0 = a + d * u0, p1 = a + d * u1, mid = (p0 + p1) * .5f; bool door = fabsf(u0 + u1 - len) < len / n * .5f;
            m.vis(beam(p0 + out * .1f + V3{0, 1.65f, 0}, p0 + out * .1f + V3{0, H, 0}, .24f, .24f)); if (door) continue;
            if (k % 2 == 1) {   // window: bright gap with bars
                for (float y : {1.95f, 3.95f}) m.vis(box({(u1 - u0) * .5f, .3f, .1f}, 0, SURF_CLOTH, 150), at(mid + out * .25f + V3{0, y, 0}, yaw)); m.vis(beam(p0 + out * .1f + V3{0, 2.28f, 0}, p1 + out * .1f + V3{0, 2.28f, 0}, .16f, .14f)); m.vis(beam(p0 + out * .1f + V3{0, 3.62f, 0}, p1 + out * .1f + V3{0, 3.62f, 0}, .16f, .14f)); for (int j = 1; j < 5; j++) m.vis(cyl(.022f, 2.3f, 3.6f, 5, SURF_METAL), lerp(p0, p1, j / 5.f) + out * .2f);
            } else { m.vis(box({(u1 - u0) * .5f, (H - 1.65f) * .5f, .1f}, 0, SURF_CLOTH, 150), at(mid + out * .25f + V3{0, (H + 1.65f) * .5f, 0}, yaw)); m.vis(beam((k & 2 ? p0 : p1) + out * .1f + V3{0, 1.75f, 0}, (k & 2 ? p1 : p0) + out * .1f + V3{0, H - .1f, 0}, .17f, .17f)); }
        }
        m.vis(beam(a + out * .1f + V3{0, 1.68f, 0}, c - d * 1.6f + out * .1f + V3{0, 1.68f, 0}, .3f, .16f)); m.vis(beam(c + d * 1.6f + out * .1f + V3{0, 1.68f, 0}, b + out * .1f + V3{0, 1.68f, 0}, .3f, .16f)); m.vis(beam(a + out * .1f + V3{0, H, 0}, b + out * .1f + V3{0, H, 0}, .34f, .3f));
        for (int k = 0; k < 10; k++) { float u = r.range(.06f, .94f) * len; if (fabsf(u - len * .5f) < 2.2f) continue; V3 p = a + d * u - out * .03f + V3{0, 1.45f, 0}; int kind = r.i(3); m.vis(cyl(.014f, 0, .05f, 5, SURF_METAL), {p, quatTo(out * -1.f)}); if (kind == 0) m.vis(extrude({{0, 0}, {.16f, 0}, {.18f, -.42f}, {.02f, -.44f}, {0, -.12f}}, -.008f, .008f, .006f, SURF_METAL, 15), at(p - out * .04f - V3{0, .22f, 0}, yaw)); else if (kind == 1) m.vis(tube(bezier({0, 0, .04f}, {0, -.25f, .02f}, {.0f, -.42f, .22f}, {0, -.18f, .2f}, 8), {.012f, .012f, .012f, .012f, .012f, .011f, .009f, .006f, .001f}, 5, SURF_METAL), at(p, yaw)); else { m.vis(cyl(.017f, -.32f, 0, 6, SURF_WOOD, 0, 90), at(p - out * .04f, yaw)); m.vis(box({.05f, .2f, .006f}, .004f, SURF_METAL, 140), at(p - out * .04f - V3{0, .5f, 0}, yaw)); } }
    }
    // open trusses with rails and hooks
    const float TR[6] = {-11, -6.6f, -2.2f, 2.2f, 6.6f, 11};
    for (float x : TR) { m.vis(beam({x, H + .05f, -Z - .3f}, {x, H + .05f, Z + .3f}, .26f, .32f)); for (float s : {-1.f, 1.f}) { m.vis(beam({x, H + .1f, s * (Z + .3f)}, {x, H + 4.4f, 0}, .2f, .24f)); m.vis(beam({x, H + .2f, s * 3.2f}, {x, H + 2.9f, s * 3.4f}, .16f, .16f)); } m.vis(beam({x, H + .1f, 0}, {x, H + 4.4f, 0}, .2f, .2f)); }
    for (int k = 0; k < 7; k++) for (float s : {-1.f, 1.f}) { float u = k / 6.f; m.vis(beam({-X - .4f, H + 4.4f - u * 4.3f, s * u * (Z + .3f)}, {X + .4f, H + 4.4f - u * 4.3f, s * u * (Z + .3f)}, .12f, .12f)); if (k > 3) { int n = 8; for (int q = 0; q < n; q++) { float x0 = lf(-X - .4f, X + .4f, (q + .5f) / n); if (r.chance(.75f)) m.vis(box({(X + .4f) / n - .02f, .025f, .82f}, 0, SURF_WOOD, 60), {V3{x0, H + 4.5f - (u - .083f) * 4.3f, s * (u - .083f) * (Z + .3f)}, quatAxis({1, 0, 0}, s * .386f)}); } } }
    for (float z : {-6.4f, 6.4f}) { m.vis(beam({-X, H - .35f, z}, {X, H - .35f, z}, .09f, .16f, SURF_METAL)); for (float x : TR) m.vis(beam({x, H - .3f, z}, {x, H, z}, .07f, .07f, SURF_METAL)); }
    // the giant bone saw nobody asked about and the window light
    m.mountains(95, 6, 18, 110); m.ground(X + 3, 95, -.6f, SURF_CLOTH, 118); m.sun({-.42f, .72f, -.36f}, 150, 9, 20, false); m.spruces(36, 26, 60, 8, 15, -.6f);

    m.players(-7.6f);
    for (float s : {-1.f, 1.f}) for (float z : {-1.6f, 0.f, 1.6f}) m.enemy(s * 11, z); for (float x : {-3.f, 0.f, 3.f}) m.enemy(x, 8.4f);
    m.block(0, 0, 2.4f);
    // hanging halves in rows, thick enough to hide behind
    std::vector<CpuMesh> meat; for (int k = 0; k < 4; k++) meat.push_back(carcass(r.range(1.75f, 2.1f), r.next()));
    int hung = 0; for (float z : {-6.4f, 6.4f}) for (int k = 0; k < 9; k++) {
        float x = -10.4f + k * 2.6f + r.range(-.3f, .3f); bool free = true; for (auto& t : m.taken) if (hypotf(t.x - x, t.z - z) < t.r + .75f) free = false; if (!free) continue;
        if (r.chance(.25f)) { m.vis(chain({x, H - .4f, z}, {x, r.range(2.2f, 2.8f), z}, .15f, .013f)); continue; }
        const CpuMesh& c = meat[hung++ % 4]; Vector3 lo, hi; c.bounds(lo, hi); float y = .42f - lo.y, yaw = r.range(-.5f, .5f) + (z > 0 ? PI : 0); m.vis(chain({x, H - .4f, z}, {x, y + .12f, z}, .15f, .013f)); m.vis(c, {x, y, z}, yaw);
        m.colBox(at({x, y - .95f, z}, yaw), {.21f, .8f, .13f}); m.block(x, z, .3f);
    }
    V3 p; for (int k = 0; k < 2; k++) if (m.spot(1.1f, 4, 8.2f, p)) {   // butcher's tables
        float yaw = r.chance(.5f) ? 0 : PI / 2; CpuMesh t; for (int q = 0; q < 3; q++) t.append(box({1.05f, .07f, .165f}, .02f, SURF_WOOD, (uint8_t)r.range(110, 150)), at({0, .87f, -.34f + q * .34f})); for (float s : {-1.f, 1.f}) for (float z : {-1.f, 1.f}) t.append(beam({s * .9f, 0, z * .38f}, {s * .85f, .82f, z * .34f}, .12f, .12f)); t.append(beam({-.88f, .3f, 0}, {.88f, .3f, 0}, .1f, .1f));
        CpuMesh h = carcass(.95f, r.next()); t.append(h, {{.55f, 1.04f, .02f}, QuaternionMultiply(quatAxis({0, 0, 1}, PI / 2 * -1), quatAxis({0, 1, 0}, 1.f))}); t.append(moved(extrude({{0, 0}, {.2f, 0}, {.21f, -.3f}, {0, -.31f}}, -.008f, .008f, .006f, SURF_METAL, 15), {{.72f, 1.22f, -.2f}, quatAxis({0, 1, 0}, .4f)})); t.append(cyl(.018f, 0, .16f, 6, SURF_WOOD, 0, 80), {{.73f, 1.22f, -.2f}, {0, 0, 0, 1}});
        m.vis(t, p, yaw); m.colBox(at(p + V3{0, .47f, 0}, yaw), {1.05f, .47f, .5f});
    }
    if (m.spot(.95f, 6, 9.f, p)) {   // cauldron over embers
        m.vis(lathe({{.3f, .18f}, {.62f, .3f}, {.78f, .62f}, {.74f, .98f}, {.8f, 1.05f}, {.8f, 1.1f}, {.7f, 1.1f}, {.66f, .95f}, {0, .93f}}, 18, SURF_METAL, 28, 0, 1, 1, 70), p); m.colCyl(p, .78f, 1.1f); for (int k = 0; k < 3; k++) { float a = k * 2.094f; m.vis(beam(p + polar(a, .5f, 0), p + polar(a, .6f, .4f), .09f, .09f, SURF_METAL)); }
        for (int k = 0; k < 5; k++) m.vis(beam(p + polar(k * 1.3f, .62f, .06f), p + polar(k * 1.3f + 2.6f, .3f, .1f), .12f, .12f)); m.vis(flame(.32f, 2), p + V3{.2f, .05f, .1f}); m.vis(flame(.28f, 4), p + V3{-.25f, .05f, -.1f}); m.vis(skull(.22f, 9, false), p + V3{.2f, .97f, .2f}, 1); m.vis(tube(bezier(p + V3{-.2f, .9f, 0}, p + V3{-.25f, 1.25f, .05f}, p + V3{-.35f, 1.45f, .1f}, p + V3{-.4f, 1.6f, .1f}, 5), .04f, 6, SURF_BONE));
    }
    for (int k = 0; k < 2; k++) m.prop(PROP_SAW, {k ? 6.2f : -6.2f, 0, k ? -3.3f : 3.3f}, k ? 0 : PI, 1, k * 1.3f), m.block(k ? 6.2f : -6.2f, k ? -3.3f : 3.3f, 1.2f);
    for (int k = 0; k < 2; k++) { V3 c{k ? 6.2f : -6.2f, .003f, k ? -3.3f : 3.3f}; m.vis(box({2.75f, .003f, .07f}, 0, SURF_STONE, 3), c); for (float s : {-1.f, 1.f}) m.vis(box({2.85f, .004f, .05f}, 0, SURF_METAL, 125), c + V3{0, 0, s * .12f}); }
    barrels(m, 4, 1, 6, 9.6f); if (m.spot(.45f, 6, 9.4f, p)) m.prop(PROP_BRAZIER, p); if (m.spot(.6f, 5, 9.f, p)) m.prop(PROP_CAGE, p + V3{0, .62f, 0}, r.f());
    return m.finish();
}

// ------------------------------------------------------------------------------------------------ 2 Klosterruinen
std::shared_ptr<const ArenaDef> arenaKlosteret(uint16_t id, uint32_t seed) {
    const float R = 14; ArenaMaker m(id, seed, "Klosterruinen", 13, {-.35f, -.55f, -.75f}, 3); Rng& r = m.r;
    m.floorDisc(R + .8f, 0, SURF_CLOTH, 12, 128); m.floorTilesRect(-4.2f, 4.2f, -11.5f, 6.f, .003f, 1.0f, .14f, false);
    m.platform(-5, 5, 7.2f, 12.4f, .8f, 1.0f); m.stairs({0, 0, 5.8f}, 0, 6.4f, 4, .2f, .36f); m.stairs({-6.44f, 0, 9.4f}, PI / 2, 2.4f, 4, .2f, .36f); m.stairs({6.44f, 0, 9.4f}, -PI / 2, 2.4f, 4, .2f, .36f);
    m.roundWall(R, .8f, 1.05f, .46f, [&, ph = r.range(0, 6)](float t) { return 1.9f + 1.5f * std::max(0.f, sinf(t * 3 + ph)) + .7f * sinf(t * 11 + ph * 2); }, {{PI, 1.6f / R}, {PI / 2, 1.6f / R}, {-PI / 2, 1.6f / R}});
    for (float g : {PI, PI / 2, -PI / 2}) m.gate(polar(g, R + .05f), g + PI, 2.4f, 2.6f, false);
    // choir wall: three lancets, the middle one still holds its tracery
    for (int k = -1; k <= 1; k++) { V3 c{k * 3.3f, .8f, 12.6f}; m.vis(arch(k ? .85f : 1.05f, k ? 2.6f : 3.6f, .5f, .7f, true, r.next(), k && r.chance(.6f) ? .5f : 1.f), c); m.vis(box({k ? .85f : 1.05f, .45f, .3f}, .03f, SURF_STONE, 125), c + V3{0, .45f, 0}); if (!k) { m.vis(cyl(.07f, .9f, 4.5f, 8, SURF_STONE), c); std::vector<V3> ring; for (int j = 0; j < 20; j++) ring.push_back(c + V3{cosf(j * PI / 10) * .5f, 5.0f + sinf(j * PI / 10) * .5f, 0}); m.vis(tube(ring, .07f, 6, SURF_STONE, true)); for (int j = 0; j < 6; j++) m.vis(tube({c + V3{0, 5, 0}, c + V3{cosf(j * PI / 3) * .5f, 5 + sinf(j * PI / 3) * .5f, 0}}, .04f, 5, SURF_STONE)); } }
    for (float s : {-1.f, 1.f}) { float y = .8f; for (int k = 0; k < 11; k++) { float w = r.range(.42f, .56f); m.vis(stone({w, .25f, .42f}, .04f, r, .03f), {s * (1.65f), y + .25f, 12.6f}); y += .5f; if (y > 5.4f) break; } y = .8f; for (int k = 0; k < 16; k++) { m.vis(stone({.55f, .25f, .45f}, .04f, r, .03f), {s * 5.05f, y + .25f, 12.6f}); y += .5f; if (y > 5 + r.range(0, 3)) break; } }
    m.colBox(at({0, 3.4f, 12.75f}), {5.6f, 3.4f, .45f});
    // altar
    m.vis(box({1.25f, .1f, .55f}, .04f, SURF_STONE, 150), {0, 1.72f, 11.2f}); m.vis(box({1.0f, .42f, .42f}, .04f, SURF_STONE, 115), {0, 1.22f, 11.2f}); m.colBox(at({0, 1.3f, 11.2f}), {1.25f, .52f, .55f}); m.vis(skull(.24f, 12), {-.55f, 1.94f, 11.1f}, PI - .3f); for (float x : {-.9f, .4f, .62f, .95f}) m.vis(candle(r.range(.18f, .34f)), {x, 1.82f, 11.25f});
    // two colonnades, seeded damage
    std::vector<float> hs[2]; const float CZ[4] = {-9.2f, -5.6f, -2.0f, 1.6f};
    for (int q = 0; q < 2; q++) for (int k = 0; k < 4; k++) {
        float s = q ? 1.f : -1.f, brk = r.chance(.5f) ? r.range(1.2f, 3.4f) : 0; hs[q].push_back(brk); V3 c{s * 5.3f, 0, CZ[k]};
        m.vis(column(.4f, 5.2f, true, brk, r.next()), c, r.i(4) * PI / 2); m.colCyl(c, .41f, brk > 0 ? brk : 5.2f); m.colBox(at(c + V3{0, .12f, 0}), {.56f, .12f, .56f}); m.block(c.x, c.z, .7f);
        if (brk > 0 && r.chance(.8f)) { V3 f = c + V3{-s * r.range(1.2f, 1.6f), .36f, r.range(-.9f, .9f)}; bool ok = true; for (auto& t : m.taken) if (hypotf(t.x - f.x, t.z - f.z) < t.r + .6f && t.r != .7f) ok = false; if (ok && k) { m.prop(PROP_COLUMN, f, r.range(0, PI)); m.block(f.x, f.z, .6f); } }
    }
    for (int q = 0; q < 2; q++) for (int k = 0; k < 3; k++) if (hs[q][k] <= 0 && (hs[q][k + 1] <= 0 || r.chance(.5f))) { float s = q ? 1.f : -1.f; CpuMesh a = arch(1.4f, .1f, .42f, .55f, false, r.next(), hs[q][k + 1] <= 0 ? 1.f : .45f); m.vis(a, {{s * 5.3f, 5.2f, (CZ[k] + CZ[k + 1]) * .5f}, quatYaw(PI / 2)}); }
    m.castle({-60, -3, 60}, 2.3f, 1.2f); m.mountains(100, 14, 40, 120); m.ground(R, 98, -.05f, SURF_CLOTH, 126); m.spruces(70, 24, 70, 8, 17); m.sun({.35f, .34f, .75f}, 150, 15, 30, false);
    for (int k = 0; k < 5; k++) { float a = r.range(0, 6.28f), d = r.range(16.5f, 21); m.vis(deadTree(r.range(5, 8), r.next()), polar(a, d)); }

    m.players(-8.4f);
    for (float s : {-1.f, 1.f}) for (float z : {-1.8f, 0.f, 1.8f}) m.enemy(s * 11.7f, z); m.enemy(-2.6f, 9.4f); m.enemy(2.6f, 9.4f); m.enemy(0, 9.2f);
    m.block(0, 0, 3); m.block(0, 5, 3.4f); m.block(-6.5f, 9.4f, 1.9f); m.block(6.5f, 9.4f, 1.9f);
    V3 p; const float SA[4] = {.72f, -.72f, 2.3f, -2.3f};
    for (int k = 0; k < 4; k++) { V3 c = polar(SA[k] + r.range(-.05f, .05f), 11.6f); m.vis(statue((k + seed) % 3, 3.3f, r.chance(.35f), r.next()), c, SA[k] + PI); m.colBox(at(c + V3{0, 1.6f, 0}, SA[k] + PI), {.46f, 1.6f, .46f}); m.block(c.x, c.z, .8f); }
    if (m.spot(.5f, 7, 11, p)) m.prop(PROP_STATUE_HEAD, p + V3{0, .45f, 0}, r.range(0, 6), 1.1f);
    for (int k = 0; k < 5; k++) if (m.spot(.45f, 7.2f, 11.6f, p)) { float yaw = r.range(-.5f, .5f); m.vis(gravestone(r.i(3), r.next()), p, yaw); m.colBox(at(p + V3{0, .42f, 0}, yaw), {.32f, .45f, .1f}); }
    for (int k = 0; k < 9; k++) { float a = r.range(0, 6.28f); V3 c = polar(a, R - .45f); m.vis(rock({r.range(.25f, .55f), r.range(.2f, .4f), r.range(.25f, .5f)}, 1, r, .3f), c + V3{0, .1f, 0}, r.range(0, 6)); }
    for (int k = 0; k < 3; k++) if (m.spot(.45f, 6.5f, 11, p)) m.prop(PROP_BRAZIER, p); barrels(m, 1, 1, 7, 11);
    return m.finish();
}

// ------------------------------------------------------------------------------------------------ 3 Galgehaugen
std::shared_ptr<const ArenaDef> arenaGalgehaugen(uint16_t id, uint32_t seed) {
    const float R = 14; ArenaMaker m(id, seed, "Galgehaugen", 13, {.55f, -.5f, -.66f}, 2); Rng& r = m.r; float ph = r.range(0, 6);
    auto H = [=](float x, float z) { float d = hypotf(x, z), t = saturate((d - 3.6f) / 7.6f), dome = 1.7f * (1 - t * t * (3 - 2 * t)); float k = saturate((d - 3.6f) / 3) * saturate((R + 2 - d) / 4); return dome + k * (.11f * sinf(x * .8f + ph) + .11f * cosf(z * .9f + ph * 2)); };
    m.floorHeight(R + 1, .8f, H, SURF_CLOTH, [&](float x, float z) { float s = sinf(hypotf(x, z) * 2.4f + sinf(atan2f(x, z) * 5) * .8f); return .96f + .10f * s; });
    // palisade, sharpened
    { int n = 104; for (int k = 0; k < n; k++) { float t = 2 * PI * k / n; bool gate = false; for (float g : {PI / 4, -PI / 4, PI * .75f, -PI * .75f}) gate |= fabsf(wrapAngle(t - g)) < 1.35f / R; if (gate) continue; float h = r.range(2.2f, 3.1f), q = r.range(.17f, .23f); m.vis(moved(lathe({{q, -.6f}, {q * .95f, h - .5f}, {q * .3f, h}, {0, h + .04f}}, 7, SURF_WOOD, 30, r.f(), 1, 1, (uint8_t)r.range(85, 145)), {polar(t, R + .1f, 0), quatAxis({cosf(t), 0, -sinf(t)}, r.range(-.05f, .05f))})); } for (int k = 0; k < 26; k++) { float a = 2 * PI * k / 26, b = 2 * PI * (k + 1) / 26; m.vis(beam(polar(a, R + .38f, 1.5f), polar(b, R + .38f, 1.5f), .1f, .14f)); }
      for (int k = 0; k < 36; k++) { float t = (k + .5f) * 2 * PI / 36; m.colBox(at(polar(t, R + .4f, 2.5f), t), {(R + 1) * tanf(PI / 36), 3.5f, .5f}); }
      for (float g : {PI / 4, -PI / 4, PI * .75f, -PI * .75f}) { V3 c = polar(g, R + .2f), s = yawRight(g); for (float q : {-1.f, 1.f}) { m.vis(beam(c + s * (q * 1.35f) - V3{0, .4f, 0}, c + s * (q * 1.35f) + V3{0, 3.5f, 0}, .3f, .3f)); m.vis(skull(.34f, 10), c + s * (q * 1.35f) + V3{0, 3.68f, 0}, g + PI); } m.vis(beam(c + s * -1.9f + V3{0, 3.1f, 0}, c + s * 1.9f + V3{0, 3.1f, 0}, .24f, .24f)); m.vis(box({1.3f, 1.5f, .1f}, 0, SURF_WOOD, 5), at(c + V3{0, 1.4f, 0} + yawForward(g) * .4f, g)); } }
    // the gallows, a little off the top so that the middle stays open
    float ga = r.range(-.35f, .35f); V3 gc = polar(ga, 4.2f); gc.y = H(gc.x, gc.z); V3 gx = yawRight(ga), up{0, 1, 0};
    for (float s : {-1.f, 1.f}) { V3 b = gc + gx * (s * 2.5f); b.y = H(b.x, b.z); m.vis(beam(b - up * .4f, V3{b.x, gc.y + 4.6f, b.z}, .3f, .3f)); m.colBox(at({b.x, gc.y + 2, b.z}, ga), {.15f, 2.6f, .15f}); m.block(b.x, b.z, .4f); V3 t{b.x, gc.y + 4.4f, b.z}; m.vis(beam(t - up * 1.1f, t - gx * (s * 1.1f), .16f, .16f)); m.vis(beam(b + yawForward(ga) * .9f - up * .5f, b + up * 1.4f, .16f, .16f)); }
    m.vis(beam(gc - gx * 3 + up * 4.6f, gc + gx * 3 + up * 4.6f, .3f, .32f)); for (float s : {-1.7f, -1.2f, 2.4f}) m.vis(crow(r.next()), gc + gx * s + up * 4.76f, r.range(0, 6));
    for (int k = -1; k <= 1; k++) {   // two tenants, one vacancy
        V3 t = gc + gx * (k * 1.35f) + up * 4.45f; if (k == 0) { m.vis(tube({t, t - up * 1.3f}, .022f, 5, SURF_CLOTH)); std::vector<V3> n; for (int j = 0; j < 12; j++) n.push_back(t - up * 1.55f + gx * (cosf(j * PI / 6) * .17f) + up * (sinf(j * PI / 6) * .25f)); m.vis(tube(n, .022f, 5, SURF_CLOTH, true)); continue; }
        m.vis(tube({t, t - up * .85f}, .02f, 5, SURF_CLOTH)); CpuMesh b = moved(skull(.25f, 10), {{0, -.98f, .05f}, QuaternionMultiply(quatAxis({0, 0, 1}, .5f * k), quatAxis({1, 0, 0}, .5f))}); b.append(ribcage(.75f, r.next()), at({0, -1.85f, 0})); for (float s : {-1.f, 1.f}) { b.append(tube({{s * .2f, -1.18f, 0}, {s * .25f, -1.5f, .02f}, {s * .22f, -1.85f, .06f}}, .022f, 5, SURF_BONE)); b.append(tube({{s * .1f, -1.88f, 0}, {s * .13f, -2.25f, .04f}, {s * .12f, -2.62f, 0}, {s * .12f, -2.66f, .12f}}, .028f, 5, SURF_BONE)); } b.append(lathe({{.24f, -2.25f}, {.2f, -1.9f}, {.21f, -1.5f}, {.15f, -1.45f}}, 9, SURF_CLOTH, 30, 0, 1, .7f, 90)); m.vis(b, t, ga + PI + k * .35f);
    }
    // gibbets and breaking wheels along the fence
    auto cage = buildPropMesh(PROP_CAGE);
    for (int k = 0; k < 3; k++) { float a = PI / 2 * k + r.range(-.2f, .2f) - PI / 2 + (k == 1 ? PI : 0); if (k == 1) a = PI + r.range(-.2f, .2f); V3 b = polar(a, 12.2f); b.y = H(b.x, b.z); m.vis(beam(b - up * .4f, b + up * 4.4f, .24f, .24f)); V3 in = polar(a, -1.4f); m.vis(beam(b + up * 4.2f, b + up * 4.2f + in, .18f, .18f)); m.vis(beam(b + up * 3.4f, b + up * 4.2f + in * .55f, .13f, .13f)); V3 c = b + in * .95f + up * 3.0f; m.vis(chain(b + in * .95f + up * 4.1f, c + up * .62f, .14f, .013f)); m.vis(cage, c, a); m.vis(ribcage(.6f, r.next()), c - up * .5f, a + PI); m.vis(skull(.22f, 9), c + up * .22f, a + PI); m.colCyl(b, .16f, 4.4f); m.block(b.x, b.z, .5f); }
    for (int k = 0; k < 4; k++) { float a = k * PI / 2 + .55f + r.range(-.1f, .1f); V3 b = polar(a, R + r.range(2.2f, 5)); m.vis(beam(b - up * 1, b + up * 5, .16f, .16f)); m.vis(wheel(.85f, 8), {b + up * 5.05f, QuaternionMultiply(quatYaw(a), quatAxis({1, 0, 0}, PI / 2 - .25f))}); m.vis(ribcage(.8f, r.next()), {b + up * 5.2f, quatAxis({1, 0, 0}, 1.4f)}); m.vis(crow(r.next()), b + up * 5.2f + V3{.5f, 0, 0}, r.range(0, 6)); }
    m.ground(R + .5f, 100, -.35f, SURF_CLOTH, 105); m.mountains(100, 12, 36, 95); m.sun({-.55f, .42f, .66f}, 150, 15, 28, false, seed & 1); m.spruces(60, 24, 75, 8, 17, -.4f); for (int k = 0; k < 9; k++) m.vis(deadTree(r.range(6, 11), r.next()), polar(k * .7f + r.range(-.2f, .2f), r.range(17, 24), -.35f));

    m.players(-8.6f); for (float g : {PI / 4, -PI / 4}) for (float s : {-.16f, 0.f, .16f}) { V3 e = polar(g + s, 11.8f); m.enemy(e.x, e.z); } for (float g : {PI * .75f, -PI * .75f}) { V3 e = polar(g, 11.8f); m.enemy(e.x, e.z); }
    m.block(0, 0, 2.6f); V3 p;
    for (int k = 0; k < 7; k++) if (m.spot(.45f, 6.5f, 11.8f, p)) { float yaw = r.range(-.6f, .6f); m.vis(gravestone(r.i(3), r.next()), p - up * .05f, yaw); m.colBox(at(p + up * .4f, yaw), {.32f, .45f, .1f}); if (r.chance(.35f)) m.vis(crow(r.next()), p + up * 1.0f, yaw); }
    if (m.spot(1.0f, 7, 10.5f, p)) { m.vis(deadTree(5.5f, r.next()), p); m.colCyl(p - up * .3f, .27f, 4); }
    for (int k = 0; k < 2; k++) if (m.spot(.8f, 6, 11, p)) { CpuMesh h; for (int q = 0; q < 9; q++) { int lay = q < 6 ? 0 : 1; float a = q * (lay ? 2.09f : 1.05f); h.append(skull(.3f, 7), at(polar(a, lay ? .17f : .36f, .13f + lay * .22f), a + r.range(-.4f, .4f))); } h.append(skull(.3f, 10), at({0, .56f, 0}, r.f())); m.vis(h, p); m.colCyl(p, .46f, .6f); }
    for (int k = 0; k < 3; k++) if (m.spot(.45f, 6, 11, p)) m.prop(PROP_BRAZIER, p); if (m.spot(.6f, 6, 11, p)) m.prop(PROP_CAGE, p + up * .62f, r.f()); barrels(m, 1, 1, 7, 11);
    return m.finish();
}
