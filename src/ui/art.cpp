#include "ui/art.h"
#include "ui/font.h"

namespace ui {
static Pts cat(Pts a, const Pts& b) { a.insert(a.end(), b.begin(), b.end()); return a; }

static void vineLeaf(Canvas& c, V2 o, float ang, float s, Color col, Color vein) {
    Aff t = c.T; c.T = t * Aff::move(o.x, o.y) * Aff::rot(ang) * Aff::scl(s, s);
    c.fill(Path().poly(smooth({{0, 0}, {.25f, -.32f}, {.5f, -.26f}, {.62f, -.42f}, {.82f, -.2f}, {1.15f, 0}, {.82f, .2f}, {.62f, .42f}, {.5f, .26f}, {.25f, .32f}}, true, 6)), col);
    c.fill(Path().line({{.05f, 0}, {.95f, 0}}, .07f, .09f, 0).line({{.35f, 0}, {.6f, -.24f}}, .05f, .05f, 0).line({{.35f, 0}, {.6f, .24f}}, .05f, .05f, 0), vein);
    c.T = t;
}
void drawVineTile(Canvas& c) {
    float h = (float)c.h, w = (float)c.w; c.T = {};
    c.fill(Path().rect(0, 0, w, h), INK);
    float b = std::max(1.f, h * .035f);
    c.fill(Path().rect(0, h * .055f, w, b).rect(0, h * .945f - b, w, b), PAPER);
    float A = h * .19f, sw = std::max(1.2f, h * .055f);
    auto y = [&](float x) { return h / 2 + sinf(x / w * 4 * PI) * A; };
    Pts s; for (int k = -8; k <= 88; k++) { float x = w * k / 80; s.push_back({x, y(x)}); }
    c.fill(Path().line(s, sw), PAPER);
    for (int k = -1; k < 5; k++) {
        float x = w * (k + .5f) / 4, dir = k & 1 ? -1.f : 1.f;     // curl + leaf in every bay
        V2 o{x + w * .02f, h / 2 - dir * h * .1f * -1};
        Pts curl; for (int j = 0; j <= 26; j++) { float t = j / 26.f, a = -dir * (PI * .15f + t * 2.6f * PI) + (dir > 0 ? 0 : 0), r = h * .27f * (1 - t * .8f); curl.push_back({o.x + cosf(a) * r, o.y - dir * h * .02f + sinf(a) * r * .86f}); }
        c.fill(Path().line(curl, sw * .75f, sw * .9f, sw * .3f), PAPER); c.fill(Path().ellipse(curl.back(), sw * .85f, sw * .85f, 12), PAPER);
        vineLeaf(c, {x - w * .115f, h / 2 + dir * h * .2f}, dir * .55f + PI, h * .2f, PAPER, INK);
        vineLeaf(c, {x + w * .07f, h / 2 - dir * h * .27f}, -dir * .25f, h * .17f, PAPER, INK);
        for (int j = 0; j < 3; j++) c.fill(Path().ellipse({x + w * (.02f + j * .013f), h / 2 + dir * h * (.33f - j * .012f)}, sw * .5f, sw * .5f, 10), PAPER);
    }
}
void drawCorner(Canvas& c) {
    float h = (float)c.h; c.T = Aff::move(h / 2, h / 2) * Aff::scl(h / 2, h / 2);
    c.fill(Path().rect(-1, -1, 2, 2), INK);
    c.fill(Path().ring({0, 0}, .84f, .05f), PAPER); c.fill(Path().ring({0, 0}, .74f, .02f), PAPER);
    for (float x : {-1.f, 1.f}) for (float y : {-1.f, 1.f}) vineLeaf(c, {x * .92f, y * .92f}, atan2f(-y, -x), .3f, PAPER, INK);
    Aff t = c.T; c.T = t * Aff::move(0, .02f) * Aff::scl(.62f, .62f); drawMotif(c, MO_SKULL); c.T = t;
}
void drawFrameCorner(Canvas& c, int style) {
    float n = (float)c.w; c.T = Aff::scl(n / 100, n / 100);        // 100 units
    float px = c.ps(); auto W = [&](float w) { return std::max(w, 1.2f * px); };
    Color m = style == 2 ? GILT : INK;
    // double rule: heavy outside, light inside. Must match frameEdge() in draw.cpp.
    c.fill(Path().rect(0, 0, 100, W(7)).rect(0, 0, W(7), 100), INK);
    c.fill(Path().rect(12, 12, 88, W(2)).rect(12, 12, W(2), 88), m);
    if (style == 1 || style == 2) {
        Path bg; bg.poly({{0, 0}, {58, 0}, {52, 24}, {24, 52}, {0, 58}}); c.fill(bg, INK);
        vineLeaf(c, {8, 8}, PI / 4, 34, style == 2 ? GILT_LT : PAPER, INK); vineLeaf(c, {16, 12}, .12f, 27, style == 2 ? GILT_LT : PAPER, INK); vineLeaf(c, {12, 16}, PI / 2 - .12f, 27, style == 2 ? GILT_LT : PAPER, INK);
        if (style == 2) { Pts s = smooth({{52, 14}, {66, 20}, {78, 13}, {90, 20}, {84, 27}}, false); c.fill(Path().line(s, W(3), W(3), 1), INK); Pts t; for (V2 v : s) t.push_back({v.y, v.x}); c.fill(Path().line(t, W(3), W(3), 1), INK); }
    } else if (style == 3) {   // thorns
        Pts s = smooth({{100, 10}, {70, 16}, {44, 9}, {18, 18}, {9, 44}, {16, 70}, {10, 100}}, false); c.fill(Path().line(s, W(6)), INK);
        for (V2 v : {V2{78, 14}, V2{58, 12}, V2{34, 11}, V2{14, 78}, V2{12, 58}, V2{11, 34}}) { V2 d = v.x > v.y ? V2{4, 16} : V2{16, 4}; V2 e{d.y * .3f, d.x * .3f}; c.fill(Path().poly({v - e, v + d, v + e}), INK); }
        Aff t = c.T; c.T = t * Aff::move(25, 25) * Aff::scl(20, 20); drawMotif(c, MO_SKULL); c.T = t;
    } else if (style == 4) { c.fill(Path().rect(0, 0, 36, 36), INK); vineLeaf(c, {6, 6}, PI / 4, 30, PAPER, INK); }
    else { c.fill(Path().poly({{0, 0}, {34, 0}, {0, 34}}), INK); c.fill(Path().ellipse({11, 11}, 5, 5, 16), PAPER); }
}
void drawFleuron(Canvas& c) {
    float h = (float)c.h; c.T = Aff::move(c.w / 2.f, h / 2) * Aff::scl(h / 2, h / 2);     // x -8..8
    for (float s : {-1.f, 1.f}) {
        c.fill(Path().line({{s * 1.6f, 0}, {s * 7.8f, 0}}, std::max(.14f, 1.4f * c.ps()), -1, 0), INK);
        c.fill(Path().line(smooth({{s * 1.2f, .1f}, {s * 2.2f, -.7f}, {s * 3.1f, -.2f}, {s * 2.6f, .3f}}, false), .16f, .2f, .05f), INK);
        vineLeaf(c, {s * 3.4f, 0}, s > 0 ? -.5f : PI + .5f, 1.1f, INK, PAPER);
    }
    c.fill(Path().poly({{0, -.95f}, {.7f, 0}, {0, .95f}, {-.7f, 0}}), INK); c.fill(Path().poly({{0, -.55f}, {.4f, 0}, {0, .55f}, {-.4f, 0}}), GILT);
}
void drawRibbonEnd(Canvas& c) {
    float h = (float)c.h; c.T = Aff::scl(h, h); float lw = std::max(.03f, 1.5f * c.ps()), w = c.w / h;
    // tail behind, folded under the main band that continues to the right
    Pts tail = {{.04f, .24f}, {w * .62f, .24f}, {w * .62f, .97f}, {.04f, .97f}, {.26f, .6f}}, tc = tail; tc.push_back(tail[0]);
    c.fill(Path().poly(tail), PAPER_DK); c.hatch(Path().poly(tail), INK, 1.4f, .055f, [&](V2 q) { return saturate((q.x / w - .22f) * 1.5f); }); c.fill(Path().line(tc, lw), INK);
    c.fill(Path().poly({{w * .4f, .8f}, {w * .62f, .8f}, {w * .62f, .97f}}), INK);
    c.fill(Path().rect(w * .4f, .04f, w, .76f), PAPER_LT); c.hatch(Path().rect(w * .4f, .04f, w * .3f, .76f), INK, 1.4f, .055f, [&](V2 q) { return saturate(.55f - (q.x - w * .4f) / (w * .2f)); });
    c.fill(Path().line({{w, .04f + lw / 2}, {w * .4f, .04f + lw / 2}, {w * .4f, .8f - lw / 2}, {w, .8f - lw / 2}}, lw), INK);
}
float phialTop() { return .30f; }
float phialBottom() { return .95f; }
void drawPhial(Canvas& c, int layer) {
    float w = (float)c.w; c.T = Aff::scl(w, w); float H = c.h / w;       // width 1, height ~1.9
    auto Y = [&](float f) { return f * H; };
    Pts body = smooth({{.38f, Y(.12f)}, {.38f, Y(.26f)}, {.1f, Y(.42f)}, {.04f, Y(.66f)}, {.12f, Y(.88f)}, {.32f, Y(.965f)}, {.68f, Y(.965f)}, {.88f, Y(.88f)}, {.96f, Y(.66f)}, {.9f, Y(.42f)}, {.62f, Y(.26f)}, {.62f, Y(.12f)}}, true, 8), bc = body; bc.push_back(body[0]);
    if (layer == 0) { c.fill(Path().poly(body), {247, 239, 216, 225}); return; }
    if (layer == 1) {
        c.fill(Path().poly(body), BLOOD);
        c.hatch(Path().poly(body), BLOOD_DK, .5f, std::max(.05f, 3.2f * c.ps()), [&](V2 q) { return saturate((q.x - .45f) * 1.3f); }); return;
    }
    float lw = std::max(.045f, 1.6f * c.ps());
    c.fill(Path().line(bc, lw), INK);
    c.fill(Path().poly({{.3f, Y(.1f)}, {.7f, Y(.1f)}, {.7f, Y(.145f)}, {.3f, Y(.145f)}}), INK);
    Pts cork = {{.38f, Y(.02f)}, {.62f, Y(.02f)}, {.6f, Y(.1f)}, {.4f, Y(.1f)}}; c.fill(Path().poly(cork), PAPER_DK); cork.push_back(cork[0]); c.fill(Path().line(cork, lw * .8f), INK);
    c.fill(Path().line(smooth({{.17f, Y(.5f)}, {.13f, Y(.66f)}, {.2f, Y(.82f)}}, false), .055f, 0, 0), alpha(PAPER_LT, .9f));
    for (int k = 1; k < 5; k++) { float y = Lerp(phialBottom(), phialTop(), k / 5.f), x = .93f - (k > 3 ? .12f : 0) - (k > 3 ? .04f : 0); c.fill(Path().line({{x - .15f, Y(y)}, {x, Y(y)}}, lw * .7f), INK); }
}
void drawThumb(Canvas& c) {
    Path o; o.ellipse({0, 0}, .66f, .92f);
    c.fillFn(o, [&](V2 q) {
        V2 p{q.x + (vnoise(q.x * 3, q.y * 3) - .5f) * .12f, q.y + .12f + (vnoise(q.x * 3 + 9, q.y * 3) - .5f) * .12f};
        float r = sqrtf(p.x * p.x * 1.6f + p.y * p.y * (p.y < 0 ? 1.1f : .55f)), f = r * 9 + atan2f(p.y, p.x) * .35f, d = fabsf(f - floorf(f) - .5f) * 2;
        float e = sqrtf(q.x * q.x / .44f + q.y * q.y / .85f), k = saturate((.72f - d) * 4) * saturate((1.02f - e) * 5) * saturate(vnoise(q.x * 7 + 3, q.y * 7) * 2.4f - .1f);
        return Color{BLOOD.r, BLOOD.g, BLOOD.b, (uint8_t)(235 * k)};
    });
}
void drawSplat(Canvas& c, uint32_t seed) {
    Rng r(seed); int n = 30; Pts p; float ph = r.range(0, 9);
    for (int k = 0; k < n; k++) { float a = k * 2 * PI / n, q = .4f + .05f * sinf(a * 3 + ph) + .03f * sinf(a * 7 + ph); p.push_back({cosf(a) * q, sinf(a) * q}); }
    Path o; o.poly(smooth(p, true, 4));
    for (int k = 0; k < 13; k++) {       // jets that end in a bead
        float a = r.range(0, 2 * PI), l = r.range(.52f, .95f), w = r.range(.03f, .08f); V2 d{cosf(a), sinf(a)};
        if (r.chance(.6f)) o.line({d * .3f, d * (l * .7f), d * l}, w * .55f, w * 2.4f, w * .5f);
        o.ellipse(d * l, w * .8f, w * .8f, 14);
    }
    for (int k = 0; k < 14; k++) { float a = r.range(0, 2 * PI), d = r.range(.55f, .98f), s = r.range(.01f, .035f); o.ellipse({cosf(a) * d, sinf(a) * d}, s, s, 10); }
    c.fill(o, BLOOD);
    c.hatch(o, BLOOD_DK, .5f, std::max(.06f, 3.2f * c.ps()), [](V2 q) { return saturate((q.x * .6f + q.y) * .8f - .02f); });
}
void drawPaperTile(Canvas& c) {
    int n = c.w;
    auto per = [&](float x, float y, int f, int s) {      // periodic noise
        float u = x * f / n, v = y * f / n; int i = (int)u, j = (int)v; u -= i; v -= j; u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v);
        auto h = [&](int a, int b) { return hash1((uint32_t)((a % f) * 7919 + (b % f) * 104729 + s * 15485863)); };
        return Lerp(Lerp(h(i, j), h(i + 1, j), u), Lerp(h(i, j + 1), h(i + 1, j + 1), u), v);
    };
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        float fx = (float)x, fy = (float)y;
        float t = (per(fx, fy, 3, 1) - .5f) * .9f + (per(fx, fy, 9, 2) - .5f) * .6f + (per(fx, fy, 40, 3) - .5f) * .3f + (hash1(x * 3571u + y * 7817u) - .5f) * .22f;
        float laid = (y % 7 == 0 ? .06f : 0);
        Color k = mixCol({241, 229, 201, 255}, {222, 205, 168, 255}, .5f + t * .75f + laid);
        uint8_t* p = &c.px[((size_t)y * n + x) * 4]; p[0] = k.r; p[1] = k.g; p[2] = k.b; p[3] = 255;
    }
    Rng r(4);
    for (int k = 0; k < n / 6; k++) {   // fibres
        V2 a{r.range(8, n - 20.f), r.range(8, n - 20.f)}; float an = r.range(0, PI), l = r.range(4, 12); V2 d{cosf(an) * l, sinf(an) * l};
        c.fill(Path().line(smooth({a, a + d * .5f + V2{r.range(-2, 2), r.range(-2, 2)}, a + d}, false, 4), .9f), Color{120, 90, 50, (uint8_t)(20 + r.i(40))});
    }
}
void drawSheet(Canvas& c, float k, uint32_t seed) {
    static const Canvas tile = [] { Canvas t(256, 256); drawPaperTile(t); return t; }();
    float so = seed * 13.7f; const float M = sheetMargin();
    std::vector<float> ex[4];      // deckle depth along each side
    for (int s = 0; s < 4; s++) {
        int n = s < 2 ? c.w : c.h; ex[s].resize(n);
        for (int i = 0; i < n; i++) { float t = i / k; ex[s][i] = M - 3.5f + vnoise(t * .05f + so, s * 9.f + .5f) * 4 + vnoise(t * .23f + so, s * 9.f + 5) * 2.4f; }
    }
    for (int y = 0; y < c.h; y++) for (int x = 0; x < c.w; x++) {
        float X = x / k, Y = y / k, R = c.w / k - X, B = c.h / k - Y;
        float d = std::min({X - ex[2][y], R - ex[3][y], Y - ex[0][x], B - ex[1][x]});
        float cx = std::min(X, R) - M, cy = std::min(Y, B) - M, rr = 9 + vnoise(X * .1f + so, Y * .1f) * 6;
        if (cx < rr && cy < rr) d = std::min(d, rr - sqrtf((rr - cx) * (rr - cx) + (rr - cy) * (rr - cy)) + 1.5f);
        uint8_t* p = &c.px[((size_t)y * c.w + x) * 4];
        float in = saturate(d * k + .5f), sh = saturate((d + M - 1) / (M - 1)); sh = sh * sh * .42f * (1 - in) * (Y < B ? .75f : 1);
        float a = in + sh; if (a <= .003f) continue;
        if (in > 0) {
            const uint8_t* q = &tile.px[((size_t)(y + (int)seed * 37) % 256 * 256 + (x + (int)seed * 91) % 256) * 4];
            float rim = saturate(d / 26), t = .62f + .38f * rim;
            Color col{(uint8_t)(q[0] * (t + .06f * (1 - rim))), (uint8_t)(q[1] * t), (uint8_t)(q[2] * (t - .08f * (1 - rim))), 255};
            col = mixCol(col, INK, saturate(1.2f - d) * .85f);
            p[0] = (uint8_t)(col.r * in / a + INK.r * sh / a); p[1] = (uint8_t)(col.g * in / a + INK.g * sh / a); p[2] = (uint8_t)(col.b * in / a + INK.b * sh / a);
        } else { p[0] = INK.r; p[1] = INK.g; p[2] = INK.b; }
        p[3] = (uint8_t)(a * 255);
    }
}
void drawMouse(Canvas& c, int button) {
    Eng e(c);
    Pts b = smooth({{0, -.7f}, {.34f, -.62f}, {.46f, -.2f}, {.46f, .4f}, {.3f, .84f}, {0, .94f}, {-.3f, .84f}, {-.46f, .4f}, {-.46f, -.2f}, {-.34f, -.62f}}, true, 8);
    e.shape(b, .3f); c.setClip(Path().poly(b));
    if (button == 0) c.fill(Path().rect(-1, -1, 1, .85f), INK);
    if (button == 1) c.fill(Path().rect(0, -1, 1, .85f), INK);
    c.fill(Path().line({{-.6f, -.15f}, {.6f, -.15f}}, e.lw).line({{0, -.8f}, {0, -.15f}}, e.lw), INK); c.clearClip();
    c.fill(Path().ellipse({0, -.42f}, .1f, .17f), INK); c.fill(Path().ellipse({0, -.42f}, .055f, .12f), button == 2 ? GILT : PAPER_LT);
    e.stroke(smooth({{0, -.7f}, {.06f, -.85f}, {-.04f, -1.0f}}, false), .06f);
}
}  // namespace ui
