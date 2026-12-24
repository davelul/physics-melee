#include "anatomy/anatomy.h"
#include "ui/art.h"

namespace ui {
namespace {
// Part outlines in part-local metres for the figure's right half (the actor's R parts); left limbs are mirrored.
const Pts& outline(PartId p) {
    static const Pts head = {{0, .165f}, {.055f, .15f}, {.09f, .085f}, {.086f, .01f}, {.066f, -.065f}, {.046f, -.1f}, {.05f, -.165f}, {-.05f, -.165f}, {-.046f, -.1f}, {-.066f, -.065f}, {-.086f, .01f}, {-.09f, .085f}, {-.055f, .15f}};
    static const Pts chest = {{.045f, .165f}, {.12f, .148f}, {.195f, .11f}, {.18f, .02f}, {.155f, -.07f}, {.138f, -.155f}, {0, -.165f}, {-.138f, -.155f}, {-.155f, -.07f}, {-.18f, .02f}, {-.195f, .11f}, {-.12f, .148f}, {-.045f, .165f}};
    static const Pts belly = {{.138f, .11f}, {.124f, .03f}, {.13f, -.05f}, {.146f, -.1f}, {0, -.11f}, {-.146f, -.1f}, {-.13f, -.05f}, {-.124f, .03f}, {-.138f, .11f}, {0, .1f}};
    static const Pts pelvis = {{.146f, .09f}, {.174f, .01f}, {.18f, -.07f}, {.1f, -.1f}, {.02f, -.135f}, {-.02f, -.135f}, {-.1f, -.1f}, {-.18f, -.07f}, {-.174f, .01f}, {-.146f, .09f}, {0, .075f}};
    static const Pts uarm = {{-.03f, .17f}, {.03f, .175f}, {.066f, .11f}, {.062f, .02f}, {.05f, -.07f}, {.045f, -.15f}, {-.04f, -.155f}, {-.052f, -.07f}, {-.06f, .03f}, {-.056f, .12f}};
    static const Pts larm = {{-.04f, .145f}, {.045f, .15f}, {.06f, .07f}, {.046f, -.03f}, {.031f, -.14f}, {-.028f, -.145f}, {-.044f, -.03f}, {-.053f, .07f}};
    static const Pts hand = {{-.027f, .1f}, {.029f, .1f}, {.046f, .05f}, {.052f, -.02f}, {.047f, -.085f}, {.036f, -.025f}, {.03f, -.11f}, {.014f, -.11f}, {.012f, -.03f}, {.004f, -.12f}, {-.012f, -.115f}, {-.01f, -.03f}, {-.024f, -.1f}, {-.036f, -.09f}, {-.03f, -.01f}, {-.055f, -.02f}, {-.082f, -.035f}, {-.075f, .01f}, {-.045f, .045f}};
    static const Pts thigh = {{-.07f, .235f}, {.075f, .25f}, {.092f, .13f}, {.084f, -.02f}, {.062f, -.17f}, {.058f, -.235f}, {-.052f, -.235f}, {-.06f, -.16f}, {-.074f, -.02f}, {-.084f, .12f}};
    static const Pts shin = {{-.05f, .22f}, {.056f, .22f}, {.054f, .14f}, {.068f, .05f}, {.05f, -.08f}, {.032f, -.205f}, {-.03f, -.205f}, {-.046f, -.08f}, {-.062f, .05f}, {-.05f, .14f}};
    static const Pts foot = {{-.03f, .055f}, {.032f, .055f}, {.05f, 0}, {.115f, -.035f}, {.12f, -.062f}, {.05f, -.072f}, {-.04f, -.06f}, {-.046f, -.02f}};
    switch (p) {
        case P_HEAD: return head; case P_CHEST: return chest; case P_BELLY: return belly; case P_PELVIS: return pelvis;
        case P_UARM_L: case P_UARM_R: return uarm; case P_LARM_L: case P_LARM_R: return larm; case P_HAND_L: case P_HAND_R: return hand;
        case P_THIGH_L: case P_THIGH_R: return thigh; case P_SHIN_L: case P_SHIN_R: return shin; default: return foot;
    }
}
bool isLeft(PartId p) { return (p >= P_UARM_L && p <= P_HAND_L) || (p >= P_THIGH_L && p <= P_FOOT_L); }
Pts mir(Pts p, float s) { for (auto& v : p) v.x *= s; return p; }
Pts scaleAbout(const Pts& p, float k, float add) {   // grow an outline outward by `add`
    Pts o; size_t n = p.size(); float ar = 0;
    for (size_t i = 0; i < n; i++) ar += p[i].x * p[(i + 1) % n].y - p[(i + 1) % n].x * p[i].y;
    for (size_t i = 0; i < n; i++) { V2 t = Vector2Normalize(p[(i + 1) % n] - p[(i + n - 1) % n]); if (ar < 0) t = t * -1.f; o.push_back(p[i] * k + V2{t.y, -t.x} * add); }
    return o;
}
}  // namespace

uint64_t FigPart::hash() const {
    uint64_t h = 1469598103934665603ull; auto mix = [&](uint64_t v) { h = (h ^ v) * 1099511628211ull; };
    mix(lost); mix(disabled); mix(armor); mix(armorHp);
    for (auto& w : wounds) { mix((uint64_t)(int64_t)(w.at.x * 200)); mix((uint64_t)(int64_t)(w.at.y * 200)); mix((uint64_t)(int64_t)(w.ang * 8)); mix((uint64_t)(w.len * 200)); mix(w.kind); }
    return h;
}
Aff figPartXf(PartId p) {
    const PartInfo& i = partInfo(p);
    auto flip = [](Vector3 v) { return V2{-v.x, v.y}; };
    V2 c = flip(i.centre);
    float s = isLeft(p) ? -1.f : 1.f;
    // Rotation about a joint, applied to everything below it.
    auto about = [&](PartId jp, float deg) { V2 j = flip(partInfo(jp).joint); return Aff::move(j.x, j.y) * Aff::rot(deg * DEG2RAD * s) * Aff::move(-j.x, -j.y); };
    Aff t = Aff::move(c.x, c.y);
    int k = isLeft(p) ? 0 : 1;
    PartId ua = k ? P_UARM_R : P_UARM_L, la = k ? P_LARM_R : P_LARM_L, ha = k ? P_HAND_R : P_HAND_L, th = k ? P_THIGH_R : P_THIGH_L, sh = k ? P_SHIN_R : P_SHIN_L;
    if (p == ua) return about(ua, 30) * t;
    if (p == la) return about(ua, 30) * about(la, 14) * t;
    if (p == ha) return about(ua, 30) * about(la, 14) * about(ha, -6) * t;
    if (p == th) return about(th, 6) * t;
    if (p == sh) return about(th, 6) * about(sh, 1) * t;
    if (p >= P_THIGH_L) return about(th, 6) * about(sh, 1) * t;
    return t;
}
Rectangle figPartRect(PartId p) {
    static Rectangle cache[PART_COUNT]; Rectangle& r = cache[p]; if (r.width > 0) return r;
    Path q; q.add(Path().poly(scaleAbout(smooth(mir(outline(p), isLeft(p) ? -1.f : 1.f), true, 4), 1, .024f)), figPartXf(p));
    V2 lo, hi; q.bounds(lo, hi); return r = {lo.x, lo.y, hi.x - lo.x, hi.y - lo.y};
}
V2 figStump(PartId p) { const PartInfo& i = partInfo(p); return (figPartXf(i.parent == P_NONE ? p : i.parent) * Aff::move(-(-partInfo(i.parent == P_NONE ? p : i.parent).centre.x), -partInfo(i.parent == P_NONE ? p : i.parent).centre.y)).ap({-i.joint.x, i.joint.y}); }

void drawFigPart(Canvas& c, PartId p, const FigPart& s) {
    Aff base = c.T; float m = isLeft(p) ? -1.f : 1.f;
    c.T = base * figPartXf(p);
    float ps = c.ps(), lw = std::max(.0075f, 1.25f * ps), fine = std::max(.0045f, .9f * ps);
    bool big = ps < .004f;
    Pts o = smooth(mir(outline(p), m), true, 5), oc = o; oc.push_back(o.front());
    Path body; body.poly(o);
    auto ln = [&](Pts q, float w, Color col = INK) { c.fill(Path().line(smooth(mir(q, m), false, 6), w, w * .3f, w * .3f), col); };
    if (s.lost) {
        // ghost: dashed outline, so the player still reads what is missing
        Pts r = resample(oc, .012f); int dash = std::max(1, (int)(1.8f * ps / .012f + .5f));
        for (size_t k = 0; k + 1 < r.size(); k++) if ((k / dash) % 2 == 0) c.fill(Path().line({r[k], r[k + 1]}, fine), alpha(INK, .5f));
        c.T = base; return;
    }
    c.fill(body, s.disabled ? PAPER_DK : PAPER_LT);
    float gap = std::max(.0125f, 3.f * ps);
    c.hatch(body, INK, .5f, gap, [&](V2 q) {
        V2 half{.08f, .15f}; if (p <= P_CHEST) half = {.18f, .15f};
        float l = q.x / half.x * .6f - q.y / half.y * .18f;                 // light from the upper left
        return saturate((l - .12f) * .62f) + (s.disabled ? .42f : 0);
    }, .18f);
    // engraved anatomy
    switch (p) {
    case P_HEAD:
        c.fill(Path().poly(smooth({{0, .17f}, {.06f, .155f}, {.096f, .09f}, {.097f, .02f}, {.08f, .03f}, {.074f, .085f}, {.03f, .115f}, {-.02f, .1f}, {-.07f, .09f}, {-.08f, .03f}, {-.097f, .02f}, {-.096f, .09f}, {-.06f, .155f}}, true)), INK);
        for (float e : {-1.f, 1.f}) { c.fill(Path().line({{e * .018f, .043f}, {e * .036f, .05f}, {e * .058f, .042f}}, fine * 1.4f), INK); c.fill(Path().ellipse({e * .036f, .026f}, std::max(.008f, 1.f * ps), std::max(.007f, .9f * ps), 12), INK); }
        c.fill(Path().line({{.002f, .03f}, {-.01f, -.012f}, {.006f, -.016f}}, fine), INK); c.fill(Path().line({{-.024f, -.043f}, {0, -.039f}, {.024f, -.043f}}, fine * 1.3f), INK);
        if (big) { c.fill(Path().line({{-.013f, -.056f}, {.013f, -.056f}}, fine * .8f), INK); for (int k = 0; k < 7; k++) c.fill(Path().line({{-.04f + k * .0133f, -.075f + fabsf(k - 3.f) * .006f}, {-.036f + k * .0123f, -.105f + fabsf(k - 3.f) * .009f}}, fine * .8f), INK); }
        break;
    case P_CHEST:
        for (float e : {-1.f, 1.f}) { c.fill(Path().line(smooth({{e * .012f, .035f}, {e * .07f, .015f}, {e * .13f, .045f}, {e * .15f, .1f}}, false), fine * 1.2f, 0, 0), INK); c.fill(Path().line({{e * .02f, .135f}, {e * .13f, .125f}}, fine, 0, 0), INK); c.fill(Path().ellipse({e * .085f, .045f}, .006f, .006f, 8), INK);
            if (big) for (int k = 0; k < 4; k++) c.fill(Path().line(smooth({{e * .03f, -.03f - k * .032f}, {e * .09f, -.045f - k * .03f}, {e * .135f, -.02f - k * .034f}}, false), fine * .9f, 0, 0), INK); }
        c.fill(Path().line({{0, .1f}, {.003f, -.1f}}, fine, 0, 0), INK); break;
    case P_BELLY:
        c.fill(Path().line({{0, .1f}, {0, -.02f}}, fine, 0, 0).ellipse({0, -.045f}, .007f, .009f, 10), INK);
        for (float y : {.06f, .015f}) for (float e : {-1.f, 1.f}) c.fill(Path().line({{e * .015f, y}, {e * .065f, y + .008f}}, fine, 0, 0), INK);
        for (float e : {-1.f, 1.f}) c.fill(Path().line({{e * .1f, .06f}, {e * .085f, -.02f}, {e * .1f, -.09f}}, fine, 0, 0), INK); break;
    case P_PELVIS: {   // loincloth
        Pts q = smooth({{-.152f, .06f}, {0, .04f}, {.152f, .06f}, {.178f, -.02f}, {.178f, -.075f}, {.1f, -.09f}, {.03f, -.15f}, {-.03f, -.15f}, {-.1f, -.09f}, {-.178f, -.075f}, {-.178f, -.02f}}, true); c.fill(Path().poly(q), PAPER_DK);
        for (int k = -3; k <= 3; k++) c.fill(Path().line({{k * .044f, .045f}, {k * .026f, -.1f + fabsf((float)k) * .012f}}, fine, 0, 0), INK); break; }
    case P_UARM_L: case P_UARM_R: ln({{-.035f, .13f}, {-.01f, .07f}, {.03f, .05f}}, fine); ln({{-.02f, .04f}, {-.012f, -.04f}, {-.02f, -.11f}}, fine); break;
    case P_LARM_L: case P_LARM_R: ln({{.01f, .12f}, {.022f, .02f}, {.01f, -.1f}}, fine); break;
    case P_HAND_L: case P_HAND_R: ln({{-.02f, .04f}, {.01f, .02f}, {.035f, .035f}}, fine); break;
    case P_THIGH_L: case P_THIGH_R: ln({{.02f, .17f}, {.035f, .02f}, {.022f, -.16f}}, fine); ln({{-.03f, .1f}, {-.034f, -.04f}, {-.026f, -.17f}}, fine); break;
    case P_SHIN_L: case P_SHIN_R: ln({{-.026f, .2f}, {0, .172f}, {.03f, .2f}}, fine * 1.2f); ln({{.002f, .14f}, {.006f, 0}, {0, -.17f}}, fine); break;
    default: for (float x : {.07f, .088f, .104f}) ln({{x, -.032f}, {x + .008f, -.058f}}, fine);
    }
    c.fill(Path().line(oc, lw), INK);
    if (s.armor && s.armorHp) {
        Pts a = scaleAbout(o, 1, .013f), ac = a; ac.push_back(a.front());
        if (p == P_HEAD) { a.clear(); for (V2 v : outline(p)) if (v.y > -.12f) a.push_back(v); a = scaleAbout(smooth(a, true, 5), 1.02f, .012f); ac = a; ac.push_back(a.front()); }
        Path ap; ap.poly(a);
        Color col = s.armor == 4 ? GILT_LT : s.armor == 1 ? Color{196, 170, 126, 255} : s.armor == 2 ? Color{206, 200, 184, 255} : Color{228, 226, 216, 255};
        c.setClip(ap);
        c.fill(ap, col);
        V2 lo, hi; ap.bounds(lo, hi);
        if (s.armor == 2) for (float y = lo.y; y < hi.y; y += gap * 1.3f) for (float x = lo.x + (int((y - lo.y) / gap / 1.3f + .5f) % 2) * gap * .7f; x < hi.x; x += gap * 1.4f) c.fill(Path().line(arc({x, y}, gap * .5f, gap * .5f, 200, 340, 6), fine), INK);
        else if (s.armor == 1) { c.hatch(ap, INK, 2.2f, gap * 1.4f, [](V2) { return .3f; }); }
        else {
            c.hatch(ap, INK, .5f, gap, [&](V2 q) { return saturate(((q.x - (lo.x + hi.x) / 2) / (hi.x - lo.x) * 1.5f - .15f) * .9f); }, .1f);
            if (p == P_HEAD) c.fill(Path().line({{-.08f, .028f}, {.08f, .028f}}, std::max(.017f, 1.8f * ps)).line({{0, .16f}, {0, -.11f}}, fine), INK);
            else if (p == P_CHEST) c.fill(Path().line({{0, .16f}, {0, -.16f}}, fine * 1.2f).line(smooth({{-.14f, -.05f}, {0, -.09f}, {.14f, -.05f}}, false), fine), INK);
            else for (float t : {.3f, .62f}) { float y = Lerp(lo.y, hi.y, t); c.fill(Path().line({{lo.x, y}, {(lo.x + hi.x) / 2, y - .014f}, {hi.x, y}}, fine * 1.1f), INK); }
        }
        // cracks and missing pieces as it gives way
        Rng r(p * 11 + 3);
        for (int k = 4; k > s.armorHp; k--) {
            V2 q{r.range(Lerp(lo.x, hi.x, .25f), Lerp(lo.x, hi.x, .75f)), r.range(Lerp(lo.y, hi.y, .2f), Lerp(lo.y, hi.y, .8f))}; float R = .3f * std::min(hi.x - lo.x, hi.y - lo.y);
            for (int j = 0; j < 4; j++) { float an = r.range(0, 2 * PI); V2 d{cosf(an), sinf(an)}, b{-d.y, d.x}; c.fill(Path().line({q, q + d * (R * .5f) + b * (R * .2f), q + d * R}, fine * 1.8f, fine * 1.8f, 0), INK); }
            if (k <= 3) { Pts h; for (int j = 0; j < 7; j++) { float an = j * 2 * PI / 7; h.push_back(q + V2{cosf(an), sinf(an)} * (R * r.range(.3f, .75f))); } c.fill(Path().poly(h), s.wounds.empty() ? PAPER_LT : BLOOD); h.push_back(h[0]); c.fill(Path().line(h, fine * 1.2f), INK); }
        }
        c.clearClip();
        c.fill(Path().line(ac, lw * 1.25f), INK);
    }
    c.setClip(body);
    for (auto& w : s.wounds) {
        V2 d{cosf(w.ang), sinf(w.ang)}, n{-d.y, d.x}; float L = std::max(w.len, 2.6f * ps);
        if (w.kind == Wound::GASH) {
            auto lens = [&](float l, float t) { Pts q; for (int k = 0; k <= 8; k++) { float u = k / 8.f * 2 - 1; q.push_back(w.at + d * (u * l) + n * (t * (1 - u * u))); } for (int k = 7; k > 0; k--) { float u = k / 8.f * 2 - 1; q.push_back(w.at + d * (u * l) - n * (t * (1 - u * u))); } return Path().poly(q); };
            float t = std::max(L * .32f, 1.5f * ps);
            c.fill(lens(L * 1.15f, t * 1.5f), INK); c.fill(lens(L, t), BLOOD);
            c.fill(Path().line({w.at, w.at + V2{.002f, -L * 1.4f - .02f}}, t * .8f, t * .8f, 0), BLOOD);
        } else if (w.kind == Wound::STAB) {
            float r = std::max(.013f, 1.9f * ps); c.fill(Path().ellipse(w.at, r * 1.4f, r * 1.4f, 14), INK); c.fill(Path().ellipse(w.at, r, r, 14), BLOOD); c.fill(Path().line({w.at, w.at + V2{0, -.05f}}, r, r, 0), BLOOD);
        } else if (w.kind == Wound::CRUSH) {
            for (int k = 0; k < 9; k++) { float a = k * 2 * PI / 9; V2 q{cosf(a), sinf(a)}; c.fill(Path().line({w.at + q * (L * .3f), w.at + q * L}, fine * 1.8f, fine * 1.8f, 0), BLOOD_DK); }
        } else c.hatch(Path().ellipse(w.at, L, L), INK, 1.9f, gap * .8f, [](V2) { return .75f; });
    }
    c.clearClip();
    c.T = base;
}
}  // namespace ui
