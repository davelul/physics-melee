#include <cstring>
#include "rogue/items.h"
#include "ui/art.h"
#include "ui/font.h"

namespace ui {
Eng::Eng(Canvas& c) : c(c) {
    hatchGap = std::max(hatchGap, 3.4f * c.ps());
    lw = std::max(lw, 1.5f * c.ps());
}
Eng& Eng::shape(const Path& p, const Pts& o, float dark, Color fill) {
    V2 lo, hi; p.bounds(lo, hi);
    V2 m = (lo + hi) * .5f; float s = std::max(hi.x - lo.x, hi.y - lo.y) * .5f + 1e-5f;
    c.fill(p, fill.a ? fill : paper);
    if (dark > 0) c.hatch(p, ink, ang, hatchGap, [=](V2 q) { float l = ((q.x - m.x) * .55f + (q.y - m.y) * .83f) / s; return saturate(dark * 1.5f * (l + .3f)); });
    Pts k = o; k.push_back(o.front());
    c.fill(Path().line(wobble(resample(k, .08f), lw * .18f, 4, seed), lw), ink);
    seed++;
    return *this;
}
Eng& Eng::shape(const Pts& o, float dark, Color fill) { return shape(Path().poly(o), o, dark, fill); }
Eng& Eng::solid(const Pts& o, Color col) { c.fill(Path().poly(o), col); return *this; }
Eng& Eng::stroke(const Pts& p, float w, Color col, bool taper) {
    if (w < 0) w = lw;
    c.fill(Path().line(p, w, taper ? w * .25f : w, taper ? w * .25f : w), col); return *this;
}
Eng& Eng::disc(V2 o, float r, float dark, Color fill) { Pts p = arc(o, r, r, 0, 360, 40); p.pop_back(); return shape(p, dark, fill); }
Eng& Eng::dot(V2 o, float r, Color col) { c.fill(Path().ellipse(o, r, r, 20), col); return *this; }
Canvas emblemCanvas(int size, float pad) {
    Canvas c(size, size); float s = size * .5f / pad;
    c.T = {s, 0, 0, s, size * .5f, size * .5f}; c.ss = size < 64 ? 8 : 5;
    return c;
}
static Pts S(std::initializer_list<V2> p, bool closed = true) { return smooth(Pts(p), closed, 8); }
static Pts tf(const Pts& p, const Aff& a) { Pts o; for (V2 v : p) o.push_back(a.ap(v)); return o; }

static void skull(Eng& e, V2 o = {0, 0}, float k = 1) {
    Aff a = Aff::move(o.x, o.y) * Aff::scl(k, k);
    float lw = e.lw; e.lw = std::max(lw * k, 1.2f * e.c.ps());
    e.shape(tf(S({{0, -.86f}, {.5f, -.74f}, {.72f, -.3f}, {.62f, .12f}, {.44f, .26f}, {.4f, .62f}, {.2f, .74f}, {-.2f, .74f}, {-.4f, .62f}, {-.44f, .26f}, {-.62f, .12f}, {-.72f, -.3f}, {-.5f, -.74f}}), a), .42f);
    for (float s : {-1.f, 1.f}) {
        e.solid(tf(S({{s * .12f, -.02f}, {s * .2f, -.24f}, {s * .42f, -.26f}, {s * .5f, -.06f}, {s * .4f, .12f}, {s * .2f, .12f}}), a));
        e.stroke(tf(S({{s * .56f, .02f}, {s * .5f, .2f}, {s * .36f, .28f}}, false), a), e.lw * .8f);
    }
    e.solid(tf({{0, .1f}, {.1f, .3f}, {0, .26f}, {-.1f, .3f}}, a));
    e.stroke(tf({{-.34f, .5f}, {0, .54f}, {.34f, .5f}}, a), e.lw * .8f);
    for (float x : {-.24f, -.12f, 0.f, .12f, .24f}) e.stroke(tf({{x, .4f}, {x, .68f}}, a), e.lw * .7f);
    e.stroke(tf(S({{.1f, -.82f}, {.02f, -.62f}, {.12f, -.52f}, {.06f, -.4f}}, false), a), e.lw * .7f);
    e.lw = lw;
}
static void sword(Eng& e, const Aff& a) {   // point up, y -0.95 .. 0.95
    e.shape(tf({{0, -.95f}, {.1f, -.78f}, {.085f, .38f}, {-.085f, .38f}, {-.1f, -.78f}}, a), 0);
    e.stroke(tf({{0, -.7f}, {0, .3f}}, a), e.lw * .9f);
    e.shape(tf(S({{-.4f, .36f}, {0, .4f}, {.4f, .36f}, {.42f, .47f}, {0, .5f}, {-.42f, .47f}}), a), .3f);
    e.shape(tf({{-.055f, .5f}, {.055f, .5f}, {.06f, .8f}, {-.06f, .8f}}, a), .9f);
    Pts pm = arc({0, .87f}, .1f, .1f, 0, 360, 20); pm.pop_back(); e.shape(tf(pm, a), .3f);
}
static void flame(Eng& e, float k = 1, V2 o = {0, 0}) {
    Aff a = Aff::move(o.x, o.y) * Aff::scl(k, k);
    e.shape(tf(S({{0, .85f}, {-.45f, .68f}, {-.58f, .25f}, {-.42f, -.12f}, {-.3f, .1f}, {-.22f, -.35f}, {.02f, -.92f}, {.08f, -.5f}, {.3f, -.2f}, {.34f, -.42f}, {.56f, .15f}, {.5f, .6f}}), a), .5f);
    e.shape(tf(S({{0, .78f}, {-.22f, .6f}, {-.2f, .3f}, {0, -.05f}, {.2f, .3f}, {.24f, .6f}}), a), 0, GILT_LT);
}
static void bone(Eng& e, const Aff& a) {
    Pts p; auto add = [&](const Pts& q) { p.insert(p.end(), q.begin(), q.end()); };
    add(arc({-.1f, -.78f}, .15f, .15f, 100, 310, 12)); add(arc({.1f, -.78f}, .15f, .15f, 230, 440, 12));
    std::reverse(p.begin(), p.end()); p.clear();
    p = S({{-.08f, -.55f}, {-.26f, -.68f}, {-.24f, -.9f}, {-.06f, -.92f}, {0, -.82f}, {.06f, -.92f}, {.24f, -.9f}, {.26f, -.68f}, {.08f, -.55f},
           {.07f, 0}, {.08f, .55f}, {.26f, .68f}, {.24f, .9f}, {.06f, .92f}, {0, .82f}, {-.06f, .92f}, {-.24f, .9f}, {-.26f, .68f}, {-.08f, .55f}, {-.07f, 0}});
    e.shape(tf(p, a), .35f);
}
static void feather(Eng& e, const Aff& a) {
    e.shape(tf(S({{0, -.95f}, {.24f, -.55f}, {.26f, .1f}, {.06f, .5f}, {-.06f, .5f}, {-.26f, .1f}, {-.2f, -.6f}}), a), .5f);
    e.stroke(tf({{0, -.85f}, {0, .95f}}, a), e.lw * 1.1f);
    for (int k = 0; k < 6; k++) { float y = -.5f + k * .17f; for (float s : {-1.f, 1.f}) e.stroke(tf({{0, y}, {s * .2f, y - .16f}}, a), e.lw * .6f); }
}

void drawMotif(Canvas& c, Motif m) {
    Eng e(c); e.seed = m * 17 + 1;
    Aff I;
    switch (m) {
    case MO_HEART:   // anatomical
        e.shape(S({{-.1f, -.42f}, {-.12f, -.85f}, {.06f, -.88f}, {.1f, -.5f}}), .3f);
        e.shape(S({{.1f, -.4f}, {.3f, -.78f}, {.46f, -.7f}, {.34f, -.32f}}), .5f);
        e.shape(S({{-.3f, -.34f}, {-.56f, -.6f}, {-.66f, -.46f}, {-.44f, -.2f}}), .3f);
        e.shape(S({{0, -.5f}, {.42f, -.36f}, {.58f, .02f}, {.4f, .5f}, {.06f, .9f}, {-.3f, .6f}, {-.56f, .1f}, {-.42f, -.34f}}), .5f, BLOOD);
        e.stroke(S({{.12f, -.44f}, {-.02f, -.1f}, {.1f, .3f}, {.04f, .7f}}, false)); e.stroke(S({{0, 0}, {-.24f, .16f}, {-.3f, .4f}}, false)); e.stroke(S({{.08f, .16f}, {.3f, .24f}, {.32f, .42f}}, false));
        break;
    case MO_SKULL: skull(e); break;
    case MO_EYE:
        e.shape(S({{-.95f, 0}, {-.5f, -.42f}, {0, -.55f}, {.5f, -.42f}, {.95f, 0}, {.5f, .4f}, {0, .5f}, {-.5f, .4f}}), .15f);
        e.disc({0, -.02f}, .34f, .5f); e.dot({0, -.02f}, .16f); e.dot({-.07f, -.1f}, .055f, PAPER_LT);
        for (int k = -3; k <= 3; k++) e.stroke({{k * .22f, -.56f + fabsf((float)k) * .05f}, {k * .28f, -.84f + fabsf((float)k) * .08f}});
        break;
    case MO_HAND: {
        Path p; Pts palm = S({{-.36f, .1f}, {.34f, .02f}, {.4f, .45f}, {.22f, .62f}, {.22f, .95f}, {-.24f, .95f}, {-.24f, .62f}, {-.4f, .45f}});
        float fx[4] = {-.29f, -.1f, .1f, .29f}, fl[4] = {-.58f, -.85f, -.88f, -.66f};
        for (int k = 0; k < 4; k++) e.shape(S({{fx[k] - .085f, .16f}, {fx[k] * 1.25f - .09f, fl[k] + .1f}, {fx[k] * 1.25f, fl[k]}, {fx[k] * 1.25f + .09f, fl[k] + .1f}, {fx[k] + .085f, .16f}}), .3f);
        e.shape(S({{.3f, .34f}, {.62f, .02f}, {.76f, -.14f}, {.84f, -.02f}, {.62f, .34f}, {.34f, .6f}}), .3f);
        e.shape(palm, .45f); e.stroke(S({{-.3f, .2f}, {0, .3f}, {.3f, .2f}}, false)); e.stroke(S({{.24f, .24f}, {.02f, .44f}, {.02f, .62f}}, false));
        break; }
    case MO_FLAME: flame(e); break;
    case MO_DROP:
        e.shape(S({{0, -.95f}, {.2f, -.5f}, {.5f, .1f}, {.48f, .55f}, {.2f, .85f}, {-.2f, .85f}, {-.48f, .55f}, {-.5f, .1f}, {-.2f, -.5f}}), .5f, BLOOD);
        e.stroke(S({{-.3f, .2f}, {-.34f, .48f}, {-.18f, .68f}}, false), .09f, PAPER_LT);
        break;
    case MO_SWORD: sword(e, Aff::rot(.6f)); break;
    case MO_COIN:
        e.disc({.2f, .28f}, .55f, .6f, GILT); e.disc({-.12f, -.16f}, .62f, .3f, GILT_LT); c.fill(Path().ring({-.12f, -.16f}, .5f, e.lw * .7f), INK);
        skull(e, {-.12f, -.16f}, .42f); break;
    case MO_CROWN:
        e.shape({{-.72f, .5f}, {-.86f, -.42f}, {-.42f, .04f}, {0, -.78f}, {.42f, .04f}, {.86f, -.42f}, {.72f, .5f}}, .45f, GILT_LT);
        e.shape({{-.74f, .46f}, {.74f, .46f}, {.72f, .74f}, {-.72f, .74f}}, .3f, GILT);
        for (V2 p : {V2{-.86f, -.5f}, V2{0, -.84f}, V2{.86f, -.5f}}) e.disc(p, .1f, 0);
        for (float x : {-.44f, 0.f, .44f}) e.dot({x, .6f}, .07f, INK);
        break;
    case MO_BONE: bone(e, Aff::rot(.75f)); bone(e, Aff::rot(-.75f)); break;
    case MO_TOOTH:
        e.shape(S({{-.5f, -.6f}, {-.2f, -.74f}, {0, -.62f}, {.22f, -.74f}, {.5f, -.6f}, {.52f, -.1f}, {.4f, .3f}, {.34f, .88f}, {.16f, .5f}, {0, .2f}, {-.16f, .5f}, {-.34f, .88f}, {-.4f, .3f}, {-.52f, -.1f}}), .45f);
        e.stroke(S({{-.3f, -.4f}, {0, -.3f}, {.3f, -.42f}}, false)); break;
    case MO_MOON: {
        Pts a = arc({0, 0}, .85f, .85f, 60, 300, 30), b = arc({.34f, 0}, .73f, .73f, 278, 82, 30); a.insert(a.end(), b.begin(), b.end());
        e.shape(a, .5f); for (V2 p : {V2{.5f, -.2f}, V2{.7f, .3f}, V2{.3f, .3f}}) { e.stroke({{p.x - .13f, p.y}, {p.x + .13f, p.y}}); e.stroke({{p.x, p.y - .13f}, {p.x, p.y + .13f}}); }
        break; }
    case MO_SUN:
        for (int k = 0; k < 16; k++) { float a = k * PI / 8, r = k % 2 ? .78f : .98f, w = .13f; e.shape({{cosf(a - w) * .5f, sinf(a - w) * .5f}, {cosf(a) * r, sinf(a) * r}, {cosf(a + w) * .5f, sinf(a + w) * .5f}}, k % 2 ? .9f : .1f, k % 2 ? NONE : GILT_LT); }
        e.disc({0, 0}, .52f, .3f); e.dot({-.18f, -.1f}, .055f); e.dot({.18f, -.1f}, .055f); e.stroke({{0, -.08f}, {-.05f, .12f}, {.05f, .13f}}); e.stroke(S({{-.18f, .24f}, {0, .3f}, {.18f, .24f}}, false));
        break;
    case MO_RAVEN: {
        Pts b = S({{-.95f, -.38f}, {-.6f, -.52f}, {-.36f, -.62f}, {-.12f, -.46f}, {0, -.18f}, {.4f, .1f}, {.95f, .52f}, {.5f, .5f}, {.1f, .5f}, {-.26f, .32f}, {-.44f, -.06f}, {-.5f, -.3f}});
        e.solid(b); e.stroke({{-.02f, .46f}, {-.06f, .88f}, {-.24f, .92f}}, .06f); e.stroke({{.14f, .46f}, {.14f, .88f}, {-.02f, .92f}}, .06f);
        e.dot({-.36f, -.44f}, .055f, PAPER_LT); for (int k = 0; k < 4; k++) e.stroke(S({{-.1f + k * .06f, -.1f + k * .13f}, {.2f + k * .1f, .06f + k * .11f}, {.5f + k * .08f, .28f + k * .06f}}, false), .035f, PAPER_LT);
        break; }
    case MO_FEATHER: feather(e, Aff::rot(.7f)); break;
    case MO_SNAKE: {
        Pts p = S({{.42f, -.6f}, {.1f, -.82f}, {-.34f, -.62f}, {-.3f, -.24f}, {.2f, -.06f}, {.46f, .22f}, {.2f, .56f}, {-.3f, .52f}, {-.6f, .72f}, {-.8f, .92f}}, false);
        c.fill(Path().line(p, .3f, .26f, .02f), INK); c.fill(Path().line(p, .19f, .18f, .01f), PAPER_LT);
        for (size_t k = 5; k + 6 < p.size(); k += 5) { V2 t = Vector2Normalize(p[k + 1] - p[k]), n{-t.y, t.x}; e.stroke({p[k] - n * .09f, p[k] + t * .06f, p[k] + n * .09f}, .04f); }
        e.shape(S({{.3f, -.72f}, {.6f, -.78f}, {.86f, -.56f}, {.6f, -.42f}, {.32f, -.46f}}), .3f); e.dot({.58f, -.64f}, .05f); e.stroke({{.84f, -.56f}, {1.0f, -.5f}}, .05f, BLOOD);
        break; }
    case MO_KEY:
        e.stroke({{0, -.2f}, {0, .92f}}, .17f, INK, false); e.stroke({{0, -.2f}, {0, .86f}}, .07f, GILT_LT, false);
        for (float y : {.52f, .76f}) e.shape({{.03f, y - .07f}, {.36f, y - .07f}, {.36f, y + .07f}, {.03f, y + .07f}}, .3f, GILT_LT);
        for (V2 p : {V2{0, -.72f}, V2{-.26f, -.42f}, V2{.26f, -.42f}}) { c.fill(Path().ring(p, .19f, .17f), INK); c.fill(Path().ring(p, .19f, .08f), GILT_LT); }
        break;
    case MO_CANDLE:
        e.shape({{-.2f, -.12f}, {.2f, -.12f}, {.2f, .62f}, {-.2f, .62f}}, .5f); e.shape(S({{-.6f, .62f}, {.6f, .62f}, {.5f, .84f}, {-.5f, .84f}}), .6f);
        e.stroke({{0, -.12f}, {0, -.26f}}, .06f, INK, false); flame(e, .36f, {0, -.52f});
        e.shape(S({{-.22f, -.14f}, {-.1f, -.1f}, {-.1f, .2f}, {-.16f, .28f}, {-.22f, .2f}}), 0);
        break;
    case MO_HOURGLASS:
        e.shape(S({{-.42f, -.66f}, {.42f, -.66f}, {.36f, -.3f}, {.06f, 0}, {.36f, .3f}, {.42f, .66f}, {-.42f, .66f}, {-.36f, .3f}, {-.06f, 0}, {-.36f, -.3f}}), .15f);
        e.solid({{-.3f, -.26f}, {.3f, -.26f}, {0, 0}}); e.solid(S({{-.36f, .62f}, {0, .3f}, {.36f, .62f}})); e.stroke({{0, 0}, {0, .5f}}, .03f);
        for (float y : {-.78f, .78f}) e.shape({{-.62f, y - .1f}, {.62f, y - .1f}, {.62f, y + .1f}, {-.62f, y + .1f}}, .5f);
        for (float x : {-.54f, .54f}) e.stroke({{x, -.7f}, {x, .7f}}, .07f, INK, false);
        break;
    case MO_LEAF:
        for (float s : {-1.f, 1.f, 0.f}) {
            Aff a = Aff::move(0, .5f) * Aff::rot(s * 1.0f);
            e.shape(tf(S({{0, .02f}, {-.2f, -.3f}, {-.32f, -.4f}, {-.2f, -.6f}, {-.24f, -.84f}, {0, -1.3f}, {.24f, -.84f}, {.2f, -.6f}, {.32f, -.4f}, {.2f, -.3f}}), a * Aff::scl(1, s ? .82f : 1)), .4f);
            e.stroke(tf({{0, 0}, {0, s ? -.9f : -1.1f}}, a));
        }
        e.stroke({{0, .4f}, {.06f, .95f}}, .09f); break;
    case MO_BOOT:
        e.shape(S({{-.42f, -.86f}, {.2f, -.86f}, {.18f, -.2f}, {.24f, .2f}, {.7f, .42f}, {.86f, .66f}, {.8f, .8f}, {-.4f, .8f}, {-.42f, .3f}, {-.34f, -.2f}}), .5f);
        e.stroke({{-.44f, .76f}, {.84f, .76f}}, .12f, INK, false); e.shape({{-.48f, -.92f}, {.26f, -.92f}, {.24f, -.66f}, {-.46f, -.66f}}, .2f);
        for (float y : {-.4f, -.2f, 0.f}) e.stroke({{-.02f, y}, {.2f, y + .08f}});
        break;
    case MO_SHIELD:
        e.shape(S({{-.68f, -.7f}, {0, -.8f}, {.68f, -.7f}, {.7f, -.1f}, {.46f, .46f}, {0, .92f}, {-.46f, .46f}, {-.7f, -.1f}}), .35f);
        c.setClip(Path().poly(S({{-.68f, -.7f}, {0, -.8f}, {.68f, -.7f}, {.7f, -.1f}, {.46f, .46f}, {0, .92f}, {-.46f, .46f}, {-.7f, -.1f}})));
        e.solid({{0, -1}, {1, -1}, {1, 0}, {0, 0}}); e.solid({{0, 0}, {0, 1}, {-1, 1}, {-1, 0}}); c.clearClip();
        c.fill(Path().line({{0, -.8f}, {0, .9f}}, .05f).line({{-.7f, 0}, {.7f, 0}}, .05f), PAPER_LT); break;
    case MO_HORN: {
        Pts a = S({{-.9f, -.3f}, {-.5f, .2f}, {0, .36f}, {.46f, .1f}, {.62f, -.4f}}, false), b = S({{.96f, -.5f}, {.86f, .3f}, {.2f, .84f}, {-.52f, .56f}, {-.96f, -.26f}}, false);
        a.insert(a.end(), b.begin(), b.end()); e.shape(a, .5f); e.shape(S({{.58f, -.42f}, {.78f, -.36f}, {.99f, -.5f}, {.8f, -.62f}}), .9f, GILT);
        for (float t : {0.f, 1.f}) e.stroke(S({{-.28f + t * .5f, .32f - t * .06f}, {-.2f + t * .56f, .5f}, {-.3f + t * .72f, .72f - t * .04f}}, false), .1f, INK, false);
        break; }
    case MO_BELL:
        e.shape(S({{-.1f, -.8f}, {.1f, -.8f}, {.32f, -.5f}, {.4f, .1f}, {.7f, .52f}, {-.7f, .52f}, {-.4f, .1f}, {-.32f, -.5f}}), .5f, GILT_LT); e.disc({0, .68f}, .15f, .6f); e.stroke({{-.62f, .4f}, {.62f, .4f}}, .06f); c.fill(Path().ring({0, -.86f}, .1f, .06f), INK); break;
    case MO_RING:
        c.fill(Path().ring({0, .22f}, .54f, .28f), INK); c.fill(Path().ring({0, .22f}, .54f, .17f), GILT_LT); c.fill(Path().line(arc({0, .22f}, .54f, .54f, -20, 100, 24), .16f, .02f, .02f), alpha(INK, .6f));
        e.shape({{0, -.95f}, {.3f, -.68f}, {.18f, -.32f}, {-.18f, -.32f}, {-.3f, -.68f}}, .5f); e.stroke({{-.3f, -.68f}, {.3f, -.68f}}); e.stroke({{0, -.95f}, {-.08f, -.68f}, {0, -.32f}, {.08f, -.68f}, {0, -.95f}}, .03f); break;
    case MO_SPIDER:
        for (float s : {-1.f, 1.f}) for (int k = 0; k < 4; k++) { float y = -.24f + k * .14f; e.stroke({{s * .14f, y}, {s * (.62f - k * .02f), y - .4f + k * .22f}, {s * (.9f - (k == 0) * .2f), y - .18f + k * .3f - (k == 0) * .34f}}, .065f); }
        e.shape(S({{0, -.12f}, {.34f, .1f}, {.36f, .52f}, {0, .84f}, {-.36f, .52f}, {-.34f, .1f}}), .9f); e.disc({0, -.24f}, .2f, .8f); e.stroke({{0, .2f}, {-.1f, .36f}, {.1f, .5f}, {0, .66f}}, .05f, PAPER_LT); e.dot({-.07f, -.34f}, .035f, PAPER_LT); e.dot({.07f, -.34f}, .035f, PAPER_LT); break;
    case MO_CHAIN:
        for (int k = 0; k < 4; k++) { V2 o{-.63f + k * .42f, .63f - k * .42f}; Aff a = Aff::move(o.x, o.y) * Aff::rot(-PI / 4); Pts p = arc({0, 0}, .34f, k % 2 ? .07f : .18f, 0, 360, 30); c.fill(Path().line(tf(p, a), .17f), INK); c.fill(Path().line(tf(p, a), .07f), PAPER_LT); }
        break;
    case MO_RUNE:
        e.shape(S({{-.5f, -.72f}, {0, -.92f}, {.46f, -.76f}, {.62f, 0}, {.56f, .8f}, {-.58f, .82f}, {-.64f, .1f}}), .45f);
        e.stroke({{-.08f, -.58f}, {-.08f, .6f}}, .11f, INK, false); e.stroke({{-.08f, -.54f}, {.28f, -.26f}, {-.08f, 0}, {.3f, .56f}}, .1f, INK, false); break;
    case MO_CHALICE:
        e.shape(S({{-.56f, -.72f}, {.56f, -.72f}, {.5f, -.2f}, {.12f, .1f}, {.1f, .46f}, {.46f, .74f}, {-.46f, .74f}, {-.1f, .46f}, {-.12f, .1f}, {-.5f, -.2f}}), .5f, GILT_LT);
        e.shape(S({{-.56f, -.72f}, {0, -.62f}, {.56f, -.72f}, {0, -.84f}}), .2f, BLOOD); e.disc({0, .26f}, .13f, .5f, GILT); break;
    case MO_STAR: {
        Pts p; for (int k = 0; k < 16; k++) { float a = k * PI / 8 - PI / 2, r = k % 2 ? .24f : k % 4 ? .62f : .96f; p.push_back({cosf(a) * r, sinf(a) * r}); }
        e.shape(p, .1f, GILT_LT); for (int k = 0; k < 8; k++) { float a = k * PI / 4 - PI / 2, r = k % 2 ? .62f : .96f; e.solid({{0, 0}, {cosf(a) * r, sinf(a) * r}, {cosf(a + PI / 8) * .24f, sinf(a + PI / 8) * .24f}}); }
        break; }
    case MO_GUT: {
        Pts p = S({{-.72f, -.7f}, {.5f, -.72f}, {.74f, -.44f}, {.4f, -.3f}, {-.5f, -.34f}, {-.74f, -.06f}, {-.4f, .1f}, {.44f, .06f}, {.72f, .3f}, {.4f, .5f}, {-.3f, .42f}, {-.5f, .64f}, {-.2f, .88f}, {.2f, .84f}}, false);
        c.fill(Path().line(p, .34f, .2f, .1f), INK); c.fill(Path().line(p, .235f, .12f, .04f), BLOOD);
        Pts q; for (size_t k = 0; k < p.size(); k++) q.push_back(p[k] + V2{-.02f, -.045f}); c.fill(Path().line(q, .05f, .01f, .01f), PAPER_LT);
        break; }
    case MO_BRAIN:
        e.shape(S({{-.1f, -.66f}, {.4f, -.6f}, {.78f, -.24f}, {.82f, .18f}, {.5f, .42f}, {.3f, .4f}, {.26f, .7f}, {.08f, .72f}, {.02f, .42f}, {-.5f, .44f}, {-.84f, .1f}, {-.7f, -.4f}}), .3f, BLOOD);
        for (int k = 0; k < 5; k++) { float x = -.56f + k * .28f; e.stroke(S({{x, -.44f + (k % 2) * .06f}, {x + .14f, -.3f}, {x - .04f, -.12f}, {x + .14f, .04f}, {x + .02f, .24f}}, false), .055f); }
        break;
    case MO_HAMMER:
        e.stroke({{0, -.4f}, {0, .95f}}, .22f, INK, false); e.stroke({{0, -.4f}, {0, .9f}}, .11f, PAPER_LT, false);
        e.shape({{-.72f, -.8f}, {.5f, -.8f}, {.86f, -.52f}, {.5f, -.32f}, {-.72f, -.32f}}, .5f); e.stroke({{-.52f, -.8f}, {-.52f, -.32f}}, .06f, INK, false); break;
    case MO_ARROWS:
        for (float r : {-.62f, 0.f, .62f}) { Aff a = Aff::rot(r); e.stroke(tf({{0, -.7f}, {0, .8f}}, a), .07f, INK, false); e.shape(tf({{0, -.98f}, {.14f, -.6f}, {0, -.68f}, {-.14f, -.6f}}, a), .4f);
            for (float s : {-1.f, 1.f}) e.shape(tf({{s * .02f, .5f}, {s * .16f, .62f}, {s * .16f, .94f}, {s * .02f, .84f}}, a), .5f); }
        break;
    case MO_BOOK:
        e.shape({{-.62f, -.84f}, {.52f, -.84f}, {.52f, .7f}, {-.62f, .7f}}, .55f); e.shape({{-.62f, .7f}, {.52f, .7f}, {.6f, .86f}, {-.54f, .86f}}, .1f); e.stroke({{-.44f, -.84f}, {-.44f, .7f}}, .06f, INK, false);
        e.stroke({{.05f, -.6f}, {.05f, .2f}}, .11f, GILT, false); e.stroke({{-.2f, -.34f}, {.3f, -.34f}}, .11f, GILT, false); for (float y : {-.5f, .36f}) e.shape({{.4f, y - .06f}, {.64f, y - .06f}, {.64f, y + .06f}, {.4f, y + .06f}}, .2f, GILT_LT); break;
    case MO_BEAST:   // snarling wolf head
        e.shape({{-.62f, -.9f}, {-.24f, -.56f}, {.12f, -.6f}, {.3f, -.96f}, {.42f, -.44f}, {.5f, -.2f}, {.92f, .02f}, {.96f, .2f}, {.5f, .26f}, {.84f, .4f}, {.72f, .54f}, {.3f, .56f}, {.1f, .9f}, {-.2f, .7f}, {-.5f, .86f}, {-.6f, .46f}, {-.86f, .34f}, {-.68f, 0}, {-.84f, -.3f}, {-.62f, -.42f}}, .55f);
        e.solid({{.12f, -.22f}, {.38f, -.12f}, {.14f, -.08f}}); e.dot({.94f, .06f}, .07f); e.stroke({{.94f, .22f}, {.4f, .3f}, {.12f, .24f}}, .05f);
        for (float x : {.44f, .6f, .76f}) e.solid({{x, .24f}, {x + .12f, .23f}, {x + .05f, .4f}}, PAPER_LT); for (int k = 0; k < 4; k++) e.stroke({{-.3f + k * .06f, -.3f + k * .22f}, {-.54f + k * .06f, -.16f + k * .24f}}); break;
    case MO_NAIL:
        for (int k = 0; k < 3; k++) { Aff a = Aff::rot(-.5f + k * .5f); e.shape(tf({{-.07f, -.72f}, {.07f, -.72f}, {.05f, .5f}, {0, .92f}, {-.05f, .5f}}, a), .4f); e.shape(tf({{-.2f, -.9f}, {.2f, -.9f}, {.17f, -.7f}, {-.17f, -.7f}}, a), .5f); } break;
    case MO_CROSS: e.shape({{-.13f, -.92f}, {.13f, -.92f}, {.13f, -.46f}, {.56f, -.46f}, {.56f, -.2f}, {.13f, -.2f}, {.13f, .92f}, {-.13f, .92f}, {-.13f, -.2f}, {-.56f, -.2f}, {-.56f, -.46f}, {-.13f, -.46f}}, .5f); e.disc({0, -.33f}, .13f, 0, GILT_LT); break;
    case MO_MASK:
        e.shape(S({{-.6f, -.7f}, {0, -.86f}, {.6f, -.7f}, {.62f, .1f}, {.3f, .7f}, {0, .9f}, {-.3f, .7f}, {-.62f, .1f}}), .4f);
        for (float s : {-1.f, 1.f}) { e.solid(S({{s * .12f, -.2f}, {s * .3f, -.38f}, {s * .5f, -.24f}, {s * .3f, -.12f}})); e.stroke(S({{s * .08f, -.42f}, {s * .3f, -.56f}, {s * .52f, -.44f}}, false), .06f); }
        e.stroke({{0, -.24f}, {-.1f, .16f}, {.08f, .18f}}); e.solid(S({{-.3f, .36f}, {0, .3f}, {.3f, .36f}, {0, .58f}})); break;
    case MO_DICE:
        e.shape({{0, -.9f}, {.8f, -.5f}, {0, -.08f}, {-.8f, -.5f}}, 0); e.shape({{-.8f, -.5f}, {0, -.08f}, {0, .9f}, {-.8f, .46f}}, .2f); e.shape({{.8f, -.5f}, {0, -.08f}, {0, .9f}, {.8f, .46f}}, .9f);
        for (V2 p : {V2{0, -.5f}, V2{-.6f, -.1f}, V2{-.4f, .22f}, V2{-.2f, .54f}}) e.dot(p, .09f); for (V2 p : {V2{.22f, .16f}, V2{.58f, .22f}, V2{.22f, .56f}, V2{.58f, -.12f}}) e.dot(p, .09f, PAPER_LT); break;
    case MO_NEEDLE:
        e.shape({{.8f, -.9f}, {.88f, -.8f}, {-.5f, .84f}, {-.6f, .76f}}, .2f); e.stroke({{-.4f, .5f}, {-.5f, .64f}}, .06f); e.stroke(S({{-.44f, .58f}, {-.8f, .1f}, {-.3f, -.3f}, {-.1f, .1f}, {.3f, .6f}, {.8f, .3f}, {.7f, .8f}}, false), .06f, BLOOD); break;
    case MO_HOOK: {
        Pts p = S({{0, -.6f}, {0, .1f}, {.12f, .5f}, {-.18f, .8f}, {-.5f, .56f}, {-.52f, .2f}}, false); c.fill(Path().line(p, .3f, .2f, .02f), INK); c.fill(Path().line(p, .16f, .1f, .01f), PAPER_LT);
        c.fill(Path().ring({0, -.74f}, .16f, .1f), INK); e.stroke({{-.52f, .4f}, {-.5f, .1f}}, .1f); e.stroke({{-.18f, .84f}, {-.18f, .98f}}, .08f, BLOOD); break; }
    case MO_BOW: {
        Pts p = S({{.5f, -.92f}, {.2f, -.66f}, {-.22f, -.3f}, {-.3f, 0}, {-.22f, .3f}, {.2f, .66f}, {.5f, .92f}}, false); c.fill(Path().line(p, .2f, .05f, .05f), INK); c.fill(Path().line(p, .09f, .01f, .01f), PAPER_LT);
        e.stroke({{.5f, -.9f}, {.5f, .9f}}, .035f, INK, false); e.stroke({{-.8f, 0}, {.5f, 0}}, .055f, INK, false); e.solid({{-.98f, 0}, {-.7f, -.12f}, {-.76f, 0}, {-.7f, .12f}}); break; }
    case MO_AXE:
        e.stroke({{.1f, -.8f}, {.1f, .95f}}, .2f, INK, false); e.stroke({{.1f, -.78f}, {.1f, .9f}}, .1f, PAPER_LT, false);
        e.shape(S({{.24f, -.7f}, {-.1f, -.6f}, {-.64f, -.92f}, {-.84f, -.36f}, {-.6f, .2f}, {-.1f, -.24f}, {.24f, -.2f}}), .4f); e.stroke(S({{-.58f, -.8f}, {-.72f, -.36f}, {-.54f, .1f}}, false), .05f); break;
    case MO_HELM:
        e.shape(S({{-.6f, .72f}, {-.64f, -.2f}, {-.42f, -.7f}, {0, -.88f}, {.42f, -.7f}, {.64f, -.2f}, {.6f, .72f}, {0, .92f}}), .5f);
        e.solid({{-.54f, -.16f}, {-.06f, -.08f}, {-.06f, .04f}, {-.54f, -.02f}}); e.solid({{.54f, -.16f}, {.06f, -.08f}, {.06f, .04f}, {.54f, -.02f}}); e.stroke({{0, -.86f}, {0, .88f}}, .08f, INK, false);
        for (float s : {-1.f, 1.f}) for (int k = 0; k < 3; k++) for (int j = 0; j < 2; j++) e.dot({s * (.18f + k * .13f), .26f + j * .18f}, .04f); break;
    case MO_LUNG:
        for (float s : {-1.f, 1.f}) { e.shape(S({{s * .1f, -.3f}, {s * .3f, -.6f}, {s * .62f, -.3f}, {s * .8f, .3f}, {s * .7f, .74f}, {s * .3f, .62f}, {s * .12f, .5f}}), .4f, BLOOD); e.stroke({{0, -.3f}, {s * .3f, 0}, {s * .5f, .4f}}, .06f); e.stroke({{s * .3f, 0}, {s * .3f, .4f}}, .045f); }
        e.stroke({{0, -.95f}, {0, -.25f}}, .15f, INK, false); e.stroke({{0, -.9f}, {0, -.3f}}, .06f, PAPER_LT, false); break;
    case MO_LIVER: e.shape(S({{-.9f, -.1f}, {-.6f, -.56f}, {0, -.56f}, {.9f, -.4f}, {.7f, -.06f}, {.1f, .3f}, {-.3f, .6f}, {-.74f, .44f}}), .5f, BLOOD); e.stroke(S({{.1f, -.52f}, {0, -.1f}, {.1f, .26f}}, false)); e.shape(S({{.02f, .22f}, {.16f, .5f}, {.06f, .72f}, {-.08f, .5f}}), .4f, GILT); break;
    case MO_ROPE: {
        Pts p = arc({0, .3f}, .46f, .56f, 60, 480, 40); p = S({{0, -.95f}, {0, -.5f}, {-.4f, -.06f}, {-.46f, .5f}, {0, .9f}, {.46f, .5f}, {.4f, -.06f}, {0, -.4f}}, false);
        c.fill(Path().line(p, .2f), INK); c.fill(Path().line(p, .12f), PAPER_LT); for (size_t k = 0; k + 1 < p.size(); k += 2) { V2 t = Vector2Normalize(p[k + 1] - p[k]), n{-t.y, t.x}; e.stroke({p[k] - n * .07f - t * .04f, p[k] + n * .07f + t * .04f}, .03f); }
        for (float y : {-.56f, -.44f, -.32f}) e.shape({{-.17f, y}, {.17f, y - .04f}, {.17f, y + .08f}, {-.17f, y + .12f}}, .3f); break; }
    case MO_BOLT: e.shape({{.3f, -.95f}, {-.5f, .1f}, {-.08f, .1f}, {-.36f, .95f}, {.54f, -.18f}, {.1f, -.18f}, {.56f, -.95f}}, .4f, GILT_LT); break;
    case MO_ARM:
        e.shape(S({{-.86f, .3f}, {-.5f, -.1f}, {-.1f, -.34f}, {.1f, -.8f}, {.34f, -.94f}, {.6f, -.82f}, {.62f, -.5f}, {.4f, -.34f}, {.42f, .1f}, {.1f, .52f}, {-.4f, .66f}, {-.7f, .74f}}), .5f);
        e.shape(S({{-.94f, .3f}, {-.78f, .26f}, {-.6f, .74f}, {-.76f, .82f}, {-.92f, .6f}}), .1f, BLOOD); e.disc({-.77f, .54f}, .08f, 0); e.stroke(S({{-.2f, -.2f}, {.1f, -.3f}, {.3f, -.1f}}, false)); for (float y : {-.84f, -.72f, -.6f}) e.stroke({{.34f, y}, {.58f, y + .03f}}); break;
    case MO_SNOW: drawStatus(c, ST_FROZEN); break;
    case MO_CLOAK:
        e.shape(S({{-.2f, -.84f}, {.2f, -.84f}, {.5f, -.4f}, {.66f, .3f}, {.96f, .76f}, {.5f, .7f}, {.2f, .9f}, {-.14f, .72f}, {-.6f, .88f}, {-.6f, .2f}, {-.46f, -.4f}}), .6f);
        for (float x : {-.3f, -.05f, .2f, .42f}) e.stroke(S({{x * .4f, -.6f}, {x * .8f, 0}, {x * 1.4f, .7f}}, false), .06f); e.disc({0, -.68f}, .13f, .2f, GILT_LT); break;
    case MO_LIPS:
        e.shape(S({{-.92f, 0}, {-.4f, -.42f}, {-.1f, -.3f}, {0, -.24f}, {.1f, -.3f}, {.4f, -.42f}, {.92f, 0}, {.4f, .5f}, {-.4f, .5f}}), .4f, BLOOD); e.solid(S({{-.7f, .0f}, {-.3f, -.12f}, {.3f, -.12f}, {.7f, .0f}, {.3f, .26f}, {-.3f, .26f}}));
        for (int k = -2; k <= 2; k++) e.solid({{k * .15f - .065f, -.12f}, {k * .15f + .065f, -.12f}, {k * .15f + .05f, .03f}, {k * .15f - .05f, .03f}}, PAPER_LT); break;
    case MO_POT:
        e.shape(S({{-.72f, -.2f}, {.72f, -.2f}, {.66f, .4f}, {.3f, .74f}, {-.3f, .74f}, {-.66f, .4f}}), .7f); e.shape(S({{-.78f, -.24f}, {0, -.36f}, {.78f, -.24f}, {0, -.1f}}), 0); for (float x : {-.4f, .4f}) e.stroke({{x, .66f}, {x * 1.2f, .92f}}, .1f, INK, false);
        for (float x : {-.3f, 0.f, .3f}) e.stroke(S({{x, -.4f}, {x + .1f, -.56f}, {x - .06f, -.72f}, {x + .06f, -.92f}}, false), .06f); break;
    case MO_HIDE:
        e.shape(S({{-.3f, -.6f}, {-.14f, -.92f}, {.14f, -.92f}, {.3f, -.6f}, {.86f, -.74f}, {.8f, -.4f}, {.5f, -.16f}, {.5f, .3f}, {.86f, .62f}, {.7f, .84f}, {.24f, .62f}, {.06f, .96f}, {-.06f, .96f}, {-.24f, .62f}, {-.7f, .84f}, {-.86f, .62f}, {-.5f, .3f}, {-.5f, -.16f}, {-.8f, -.4f}, {-.86f, -.74f}}), .45f, PAPER_DK); e.stroke(S({{0, -.6f}, {.04f, 0}, {0, .6f}}, false)); break;
    case MO_GIANT: case MO_DWARF: {
        auto man = [&](float x, float base, float h) { Aff a = Aff::move(x, base) * Aff::scl(h, h); e.solid(tf(S({{-.12f, -1.f}, {.12f, -1.f}, {.13f, -.82f}, {.34f, -.74f}, {.38f, -.36f}, {.27f, -.36f}, {.22f, -.58f}, {.2f, 0}, {.05f, 0}, {0, -.36f}, {-.05f, 0}, {-.2f, 0}, {-.22f, -.58f}, {-.27f, -.36f}, {-.38f, -.36f}, {-.34f, -.74f}, {-.13f, -.82f}}), a)); };
        if (m == MO_GIANT) { man(.18f, .9f, 1.8f); e.shape(S({{-.72f, .5f}, {-.6f, .5f}, {-.56f, .9f}, {-.76f, .9f}}), 0); } else { man(.3f, .9f, .75f); e.stroke({{-.5f, -.9f}, {-.5f, .9f}}, .07f, INK, false); for (int k = 0; k < 8; k++) e.stroke({{-.5f, -.85f + k * .24f}, {k % 2 ? -.3f : -.16f, -.85f + k * .24f}}, .05f, INK, false); }
        e.stroke({{-.95f, .92f}, {.95f, .92f}}, .06f); break; }
    case MO_WHALE:
        e.shape(S({{-.9f, .1f}, {-.7f, -.3f}, {-.2f, -.42f}, {.3f, -.2f}, {.62f, .1f}, {.66f, -.3f}, {.5f, -.62f}, {.76f, -.5f}, {.96f, -.64f}, {.88f, -.2f}, {.8f, .3f}, {.3f, .56f}, {-.4f, .56f}, {-.86f, .4f}}), .55f);
        e.dot({-.6f, .04f}, .055f); e.stroke(S({{-.86f, .24f}, {-.5f, .28f}, {-.3f, .16f}}, false)); e.stroke(S({{-.4f, -.44f}, {-.42f, -.7f}, {-.66f, -.84f}}, false), .07f); e.stroke(S({{-.4f, -.44f}, {-.36f, -.74f}, {-.12f, -.86f}}, false), .07f); break;
    case MO_BOMB: skull(e, {0, .2f}, .82f); e.stroke(S({{.1f, -.46f}, {.2f, -.7f}, {.44f, -.72f}}, false), .08f); flame(e, .24f, {.52f, -.8f}); break;
    case MO_THUMB: {
        e.shape(S({{-.3f, .92f}, {-.34f, .2f}, {-.36f, -.4f}, {-.2f, -.84f}, {.2f, -.84f}, {.36f, -.4f}, {.34f, .2f}, {.3f, .92f}}), .4f); e.shape(S({{-.2f, -.3f}, {-.17f, -.66f}, {.17f, -.66f}, {.2f, -.3f}, {0, -.2f}}), 0);
        for (float y : {.0f, .1f, .2f}) e.stroke({{-.2f, y}, {.2f, y}}); e.shape(S({{-.36f, .74f}, {0, .66f}, {.36f, .74f}, {.34f, .96f}, {-.34f, .96f}}), .2f, BLOOD); break; }
    default:
        e.disc({0, -.3f}, .6f, .1f, GILT); e.disc({0, -.3f}, .46f, .3f); e.stroke({{-.2f, -.5f}, {.1f, -.2f}}); e.stroke({{0, -.56f}, {.24f, -.32f}}); e.shape({{-.09f, .3f}, {.09f, .3f}, {.11f, .95f}, {-.11f, .95f}}, .7f); break;
    }
}

Motif relicMotif(uint16_t id) {
    struct K { const char* w; Motif m; };
    // Longer, more specific words first: "ravn" must not lose to "av", "hjerne" not to "hjerte".
    static const K ks[] = {{"blodpølse", MO_GUT}, {"skrangle", MO_BONE}, {"beinnøkkel", MO_KEY}, {"tommel", MO_THUMB}, {"overarm", MO_ARM}, {"lemmen", MO_ARM}, {"glassmann", MO_HOURGLASS}, {"blodpakt", MO_THUMB}, {"blodbånd", MO_CHAIN}, {"kjedelyn", MO_BOLT}, {"torden", MO_BOLT}, {"lyn", MO_BOLT}, {"vinter", MO_SNOW}, {"frost", MO_SNOW}, {"kruttskalle", MO_BOMB}, {"krutt", MO_BOMB}, {"kull", MO_FLAME}, {"kappe", MO_CLOAK}, {"ord", MO_LIPS}, {"grøt", MO_POT}, {"gryte", MO_POT}, {"hud", MO_HIDE}, {"skinn", MO_HIDE},
        {"jotun", MO_GIANT}, {"dverg", MO_DWARF}, {"hval", MO_WHALE}, {"gribb", MO_RAVEN}, {"gjøgler", MO_MASK}, {"halshugger", MO_AXE}, {"likkast", MO_HAND}, {"hender", MO_HAND}, {"ting", MO_DICE}, {"reservedel", MO_NEEDLE}, {"tyngd", MO_HAMMER}, {"rust", MO_HELM}, {"mansjett", MO_NAIL}, {"pigg", MO_NAIL}, {"handel", MO_COIN}, {"dødsdans", MO_SKULL}, {"kjeve", MO_BEAST}, {"hjerne", MO_BRAIN}, {"hjert", MO_HEART}, {"skall", MO_SKULL}, {"dødning", MO_SKULL}, {"tarm", MO_GUT}, {"innvoll", MO_GUT}, {"slakter", MO_HOOK}, {"krok", MO_HOOK}, {"lunge", MO_LUNG}, {"pust", MO_LUNG}, {"lever", MO_LIVER}, {"galle", MO_LIVER},
        {"øye", MO_EYE}, {"blikk", MO_EYE}, {"finger", MO_HAND}, {"hånd", MO_HAND}, {"neve", MO_HAND}, {"hanske", MO_HAND}, {"grep", MO_HAND}, {"krone", MO_CROWN}, {"konge", MO_CROWN}, {"terning", MO_DICE}, {"gambl", MO_DICE}, {"tann", MO_TOOTH}, {"tenner", MO_TOOTH}, {"måne", MO_MOON}, {"natt", MO_MOON},
        {"glorie", MO_SUN}, {"solen", MO_SUN}, {"sol", MO_SUN}, {"ravn", MO_RAVEN}, {"kråke", MO_RAVEN}, {"fjær", MO_FEATHER}, {"vinge", MO_FEATHER}, {"orm", MO_SNAKE}, {"slange", MO_SNAKE}, {"gift", MO_SNAKE}, {"nøkkel", MO_KEY}, {"edderkopp", MO_SPIDER}, {"spindel", MO_SPIDER}, {"talg", MO_CANDLE}, {"voks", MO_CANDLE}, {"timeglass", MO_HOURGLASS}, {"tidens", MO_HOURGLASS},
        {"flamme", MO_FLAME}, {"ild", MO_FLAME}, {"brann", MO_FLAME}, {"glo", MO_FLAME}, {"olje", MO_FLAME}, {"støvl", MO_BOOT}, {"støvel", MO_BOOT}, {"sko", MO_BOOT}, {"lenke", MO_CHAIN}, {"kjetting", MO_CHAIN}, {"rune", MO_RUNE}, {"slipe", MO_RUNE}, {"bryne", MO_RUNE}, {"stein", MO_RUNE}, {"beger", MO_CHALICE}, {"kalk", MO_CHALICE}, {"mjød", MO_CHALICE}, {"vin", MO_CHALICE}, {"øl", MO_CHALICE}, {"drikk", MO_CHALICE},
        {"klokke", MO_BELL}, {"bjelle", MO_BELL}, {"nål", MO_NEEDLE}, {"tråd", MO_NEEDLE}, {"sutur", MO_NEEDLE}, {"nagle", MO_NAIL}, {"spiker", MO_NAIL}, {"hammer", MO_HAMMER}, {"ambolt", MO_HAMMER}, {"smed", MO_HAMMER}, {"speil", MO_MIRROR}, {"maske", MO_MASK}, {"narr", MO_MASK}, {"hjelm", MO_HELM}, {"løkke", MO_ROPE}, {"galge", MO_ROPE}, {"tau", MO_ROPE}, {"rep", MO_ROPE}, {"bueskytter", MO_BOW}, {"buestreng", MO_BOW}, {"streng", MO_BOW}, {"pil", MO_ARROWS}, {"kogger", MO_ARROWS}, {"øks", MO_AXE},
        {"bøddel", MO_AXE}, {"ulv", MO_BEAST}, {"bjørn", MO_BEAST}, {"berserk", MO_BEAST}, {"hund", MO_BEAST}, {"villdyr", MO_BEAST}, {"horn", MO_HORN}, {"bok", MO_BOOK}, {"bønn", MO_BOOK}, {"vers", MO_BOOK}, {"kors", MO_CROSS}, {"helgen", MO_CROSS}, {"munk", MO_CROSS}, {"prest", MO_CROSS}, {"ringen", MO_RING}, {"ring", MO_RING}, {"mynt", MO_COIN}, {"gull", MO_COIN}, {"pung", MO_COIN}, {"skjold", MO_SHIELD}, {"vern", MO_SHIELD},
        {"stjerne", MO_STAR}, {"lykke", MO_STAR}, {"løv", MO_LEAF}, {"urt", MO_LEAF}, {"rot", MO_LEAF}, {"eike", MO_LEAF}, {"bein", MO_BONE}, {"knok", MO_BONE}, {"ribbe", MO_BONE}, {"sverd", MO_SWORD}, {"klinge", MO_SWORD}, {"egg", MO_SWORD}, {"lys", MO_CANDLE}, {"blod", MO_DROP}, {"igle", MO_DROP}, {"tåre", MO_DROP}};
    const RelicDef& r = relicDef(id);
    auto low = [](const char* s) { std::string u = s ? s : "", o; for (char32_t c : utf8(u)) { if ((c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE)) c += 32; o += utf8enc(c); } return o; };
    std::string n = low(r.name);
    for (auto& k : ks) if (n.find(k.w) != std::string::npos) return k.m;
    n = low(r.desc);
    for (auto& k : ks) if (strlen(k.w) > 3 && n.find(k.w) != std::string::npos) return k.m;
    return (Motif)(hash1(id * 977u + 5) * (float)(int)MO_COUNT);
}

void drawRelic(Canvas& c, uint16_t id) {
    const RelicDef& r = relicDef(id);
    Aff base = c.T; Rng rng(id * 31 + 7);
    Eng e(c); e.seed = id;
    int shape = id % 5, rays = 14 + rng.i(14);
    bool dark = r.rarity >= 2;
    // medallion: the outline, the ground pattern and the number of rays differ from relic to relic
    Pts o;
    int n = 96;
    for (int k = 0; k < n; k++) {
        float a = k * 2 * PI / n, q = 1;
        switch (shape) {
            case 0: q = .96f; break;
            case 1: q = .8f + .16f * fabsf(cosf(a * 2)); break;                          // quatrefoil
            case 2: q = .97f * cosf(PI / 8) / cosf(fmodf(a + PI / 8, PI / 4) - PI / 8); break;  // octagon
            case 3: q = .86f + .1f * fabsf(sinf(a * 6)); break;                          // scalloped
            default: q = .9f + .06f * cosf(a * 12);                                      // cog
        }
        o.push_back({cosf(a) * q, sinf(a) * q});
    }
    Color ring = r.rarity == 3 ? BLOOD_DK : r.rarity >= 1 ? GILT : PAPER_DK;
    c.fill(Path().poly(o), INK);
    c.fill(Path().add(Path().poly(o), Aff::scl(.93f, .93f)), ring);
    c.fill(Path().add(Path().poly(o), Aff::scl(.84f, .84f)), INK);
    c.fill(Path().add(Path().poly(o), Aff::scl(.79f, .79f)), dark ? INK : PAPER);
    c.setClip(Path().add(Path().poly(o), Aff::scl(.79f, .79f)));
    Color g = dark ? PAPER : INK;
    if (c.w >= 40) switch (rng.i(3)) {
        case 0: for (int k = 0; k < rays; k++) { float a = k * 2 * PI / rays; e.stroke({{cosf(a) * .3f, sinf(a) * .3f}, {cosf(a) * .85f, sinf(a) * .85f}}, .035f, alpha(g, .55f)); } break;
        case 1: for (float q = .3f; q < .8f; q += .1f) c.fill(Path().ring({0, 0}, q, .022f), alpha(g, .5f)); break;
        default: for (int k = 0; k < 40; k++) e.dot({rng.range(-.8f, .8f), rng.range(-.8f, .8f)}, .025f, alpha(g, .6f));
    }
    c.clearClip();
    // the motif, first as a halo so that it stands clear of the ground
    Canvas m(c.w, c.h); m.ss = c.ss; m.T = base * Aff::scl(.62f, .62f);
    drawMotif(m, relicMotif(id)); m.halo(std::max(1.5f, c.w * .018f), dark ? PAPER_LT : PAPER);
    for (int y = 0; y < c.h; y++) for (int x = 0; x < c.w; x++) { uint8_t* p = &m.px[((size_t)y * c.w + x) * 4]; if (p[3]) c.blend(x, y, {p[0], p[1], p[2], 255}, p[3] / 255.f); }
}

void drawStatus(Canvas& c, uint32_t bit) {
    Eng e(c);
    switch (bit) {
        case ST_BLEED: drawMotif(c, MO_DROP); break;
        case ST_BURN: drawMotif(c, MO_FLAME); break;
        case ST_POISON: drawMotif(c, MO_SNAKE); break;
        case ST_STUN: drawMotif(c, MO_STAR); break;
        case ST_FROZEN: for (int k = 0; k < 6; k++) { Aff a = Aff::rot(k * PI / 3); e.stroke(tf({{0, 0}, {0, -.92f}}, a), .11f, INK, false); e.stroke(tf({{-.22f, -.8f}, {0, -.58f}, {.22f, -.8f}}, a), .09f, INK, false); e.stroke(tf({{-.18f, -.5f}, {0, -.32f}, {.18f, -.5f}}, a), .08f, INK, false); } break;
        case ST_ENRAGED: drawMotif(c, MO_BEAST); break;
        case ST_DOWN: drawMotif(c, MO_HOURGLASS); break;
        case ST_KNOCKED: drawMotif(c, MO_BOOT); break;
        case ST_BLIND: drawMotif(c, MO_EYE); e.stroke({{-.85f, .8f}, {.85f, -.8f}}, .22f, PAPER_LT, false); e.stroke({{-.85f, .8f}, {.85f, -.8f}}, .12f, INK, false); break;
        default: drawMotif(c, MO_STAR);
    }
}
void drawItem(Canvas& c, uint8_t kind, uint16_t item) {
    switch (kind) {
        case IK_WEAPON: drawWeapon(c, item); break;
        case IK_ARMOR: drawArmor(c, item); break;
        case IK_RELIC: drawRelic(c, item); break;
        case IK_HEAL: drawMotif(c, MO_CHALICE); break;
        case IK_ARROWS: drawMotif(c, MO_ARROWS); break;
        case IK_GOLD: drawMotif(c, MO_COIN); break;
        case IK_REPAIR: drawMotif(c, MO_HAMMER); break;
        case IK_LIMB: drawMotif(c, MO_NEEDLE); break;
    }
}
}  // namespace ui
