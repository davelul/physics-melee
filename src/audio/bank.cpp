#include "audio/bank.h"

namespace snd {
const SfxDef SFX[SFX_COUNT] = {
#define X(name, n, loud, inst, prio, ref, send) {#name, n, loud, inst, prio, ref, send},
    SND_LIST(X)
#undef X
};

// ---- blades through the air ----
// The hiss of a blade is vortex shedding: its pitch follows the speed, so it rises to the middle of the swing and falls.
static Buf whoosh(Rand& r, float dur, float fPeak, float thickness, float rumble) {
    Buf b(dur, 32000); Svf a, c, l; OnePole flut; flut.set(26, b.sr);
    float peakAt = r.range(.42f, .58f), w = r.range(.17f, .22f), det = r.range(1.7f, 2.2f);
    for (int i = 0; i < b.n(); i++) {
        float t = (float)i / b.n(), x = (t - peakAt) / (t < peakAt ? w : w * 1.25f), v = std::exp(-.5f * x * x);
        if ((i & 15) == 0) { float f = fPeak * (.25f + .75f * v); a.set(f, 3.2f / thickness, b.sr); c.set(f * det, 2.2f, b.sr); l.set(60 + 220 * v, 1.2f, b.sr); }
        float n = r.n(), fl = 1 + 2.5f * flut.lp(r.n()) * 3;
        b.d[i] = (a.bp(n) * 1.6f + c.bp(n) * .5f * v + l.bp(n) * rumble * 3) * v * v * std::max(.2f, fl);
    }
    return b;
}
static void chainRattle(Buf& b, float t, float dur, int links, float gain, Rand& r) {
    for (int k = 0; k < links; k++) bar(b, t + dur * r.u(), r.range(1500, 3600), r.range(.03f, .09f), .8f, gain * r.expRange(.15f, 1), 3, r);
}

// ---- meat ----
static void wetBody(Buf& b, float t, float size, float gain, Rand& r) {
    thump(b, t, 170 / size, 62 / size, .018f, .13f * size, gain, 1.6f);
    hiss(b, t, .06f * size, LP, 1100, 350, .8f, .0008f, .014f * size, gain * 1.1f, r);
}
static void sliceEdge(Buf& b, float t, float dur, float gain, Rand& r) {
    hiss(b, t, dur, BP, r.range(6500, 8500), r.range(1900, 2600), 1.1f, .004f, dur * .4f, gain * 1.3f, r);
    hiss(b, t + .004f, dur * 1.2f, BP, r.range(2600, 3400), 900, 1.6f, .006f, dur * .45f, gain * 1.1f, r);
}
static Buf dismember(Rand& r, float size) {
    Buf b(1.15f * size);
    sliceEdge(b, 0, .07f, .9f, r);
    wetBody(b, .008f, 1.35f * size, 1.35f, r);
    snaps(b, .014f, .05f, 7, 900, 3600, 1.0f, r);
    ring(b, .014f, {{r.range(360, 470), .8f, .05f}, {r.range(780, 980), .6f, .035f}}, 1, r);
    squelch(b, .03f, .34f * size, 260, 1900, 75, .12f, 1.15f, r);
    squelch(b, .16f, .7f * size, 180, 1100, 34, .22f, .7f, r);
    droplets(b, .22f, .8f * size, 16, .28f, r);
    return b;
}

// ---- metal ----
static void strike(Buf& b, float t, float gain, float tone, Rand& r) {      // the contact itself: a click and a short burst
    hiss(b, t, .014f, HP, 2500 * tone, 2500 * tone, .7f, .00005f, .0016f, gain * 1.2f, r);
    hiss(b, t, .05f, BP, 3200 * tone, 1500 * tone, .9f, .0002f, .009f, gain * .8f, r);
}
static Buf clash(Rand& r, bool heavy) {
    Buf b(heavy ? 1.9f : 1.15f);
    float f = heavy ? r.range(300, 430) : r.range(560, 860), t60 = heavy ? r.range(1.5f, 2.0f) : r.range(.75f, 1.15f);
    strike(b, 0, heavy ? 1.2f : .9f, 1, r);
    bar(b, .0003f, f, t60, .83f, .34f, 7, r);                               // two blades, never in tune with each other
    bar(b, .0006f, f * r.range(1.13f, 1.42f), t60 * .8f, .86f, .3f, 7, r);
    if (heavy) { thump(b, 0, 210, 95, .012f, .16f, .75f, 1.5f); bar(b, .028f, f * r.range(1.8f, 2.2f), .5f, .8f, .12f, 5, r); }
    // edges grating past each other
    hiss(b, .008f, heavy ? .16f : .09f, BP, r.range(4200, 6200), r.range(2800, 7600), 3.5f, .01f, .05f, heavy ? .35f : .28f, r);
    if (heavy) { waveshape(b, 1.6f); room(b, 1, .2f); }
    return b;
}
static void plateHit(Buf& b, float t, float f, float t60, float gain, Rand& r) {
    strike(b, t, gain * .8f, .8f, r);
    plate(b, t, f, t60, .86f, gain * .2f, 13, r);
    thump(b, t, 240, 120, .01f, .09f, gain * .6f, 1.3f);
}
static void mailRings(Buf& b, float t, float dur, int n, float gain, Rand& r) {
    for (int k = 0; k < n; k++) {
        float at = t + dur * std::pow(r.u(), 1.8f), f = r.expRange(2600, 7800), d = r.range(.02f, .07f), g = gain * r.expRange(.12f, 1);
        ring(b, at, {{f, 1, d}, {f * 1.47f, .6f, d * .7f}, {f * 2.09f, .4f, d * .5f}}, g * .35f, r);
    }
}
static void clatter(Buf& b, float t, float first, int bounces, float f, float t60, float gain, bool isPlate, Rand& r) {
    float gap = first, at = t;
    for (int k = 0; k < bounces; k++) {
        float g = gain * std::pow(.68f, (float)k) * r.range(.7f, 1.1f), ff = f * r.range(.85f, 1.25f);
        hiss(b, at, .01f, HP, 2200, 2200, .7f, 0, .0014f, g * .8f, r);
        if (isPlate) plate(b, at, ff, t60 * r.range(.5f, 1), .85f, g * .22f, 10, r); else bar(b, at, ff, t60 * r.range(.5f, 1), .85f, g * .32f, 6, r);
        at += gap; gap *= r.range(.6f, .82f);
    }
}

// ---- wood ----
static void woodKnock(Buf& b, float t, float f, float t60, float gain, Rand& r) {
    ring(b, t, {{f, 1, t60}, {f * 1.62f, .7f, t60 * .7f}, {f * 2.41f, .55f, t60 * .5f}, {f * 3.55f, .35f, t60 * .35f}, {f * 5.1f, .25f, t60 * .25f}}, gain * .5f, r);
    hiss(b, t, .02f, BP, 1900, 900, .8f, .0001f, .004f, gain, r);
}
static void skin(Buf& b, float t, float f, float t60, float gain, float drop, Rand& r) {      // drum membrane
    ring(b, t, {{f * 1.594f, .5f, t60 * .55f}, {f * 2.136f, .38f, t60 * .4f}, {f * 2.296f, .25f, t60 * .4f}, {f * 2.653f, .22f, t60 * .3f}, {f * 3.156f, .16f, t60 * .25f}, {f * 3.6f, .12f, t60 * .2f}}, gain * .5f, r);
    thump(b, t, f * (1 + drop), f, .022f, t60, gain, 1.5f);
}
static void creak(Buf& b, float t, float dur, float rate0, float rate1, float f, float gain, Rand& r) {   // stick-slip
    float p = 0; int s = b.at(t), e = std::min(b.n(), s + (int)(dur * b.sr)); float next = 1; std::vector<float> ex(b.d.size());
    for (int i = s; i < e; i++) {
        float u = (float)(i - s) / (e - s); p += mixf(rate0, rate1, u) / b.sr;
        if (p >= next) { ex[i] = r.range(.4f, 1) * std::sin(3.1416f * std::min(1.f, u * 1.1f + .08f)); next = p + r.range(.55f, 1.5f); }
    }
    Svf a, c, d; a.set(f, 14, b.sr); c.set(f * 1.83f, 16, b.sr); d.set(f * 3.1f, 11, b.sr);
    for (int i = s; i < b.n(); i++) b.d[i] += (a.bp(ex[i]) + .8f * c.bp(ex[i]) + .6f * d.bp(ex[i])) * gain * 14;
}

// ---- throats ----
static Utter vGrunt(Rand& r) {
    Utter u; u.dur = r.range(.16f, .32f); float f = r.range(105, 145);
    u.f0 = {{0, f * 1.1f}, {.25f, f * r.range(1.2f, 1.5f)}, {1, f * .8f}}; u.amp = {{0, .2f}, {.15f, 1}, {.5f, .7f}, {1, .05f}};
    u.vowels = r.chance(.5f) ? std::vector<std::pair<float, char>>{{0.f, 'm'}, {.2f, 'w'}, {1.f, 'm'}} : std::vector<std::pair<float, char>>{{0.f, 'w'}, {.6f, 'o'}, {1.f, 'u'}};
    u.effort = r.range(.45f, .65f); u.rough = r.range(.1f, .35f); u.breath = .35f; return u;
}
static Utter vPain(Rand& r) {
    Utter u; u.dur = r.range(.32f, .7f); float f = r.range(170, 235), up = r.range(1.35f, 1.8f);
    u.f0 = {{0, f}, {.18f, f * up}, {.5f, f * up * r.range(.85f, 1)}, {1, f * r.range(.6f, .8f)}};
    u.amp = {{0, .3f}, {.08f, 1}, {.55f, .75f}, {1, .04f}};
    const char v[3] = {'a', 'A', 'o'}; char a = v[r.i(3)]; u.vowels = {{0.f, 'w'}, {.12f, a}, {.6f, a}, {1.f, r.chance(.4f) ? 'm' : 'w'}};
    u.effort = r.range(.7f, .9f); u.rough = r.range(.25f, .6f); u.breath = .22f; return u;
}
static Utter vScream(Rand& r) {
    Utter u; u.dur = r.range(.95f, 1.6f); float f = r.range(270, 370), up = r.range(1.35f, 1.7f);
    u.f0 = {{0, f * .75f}, {.1f, f * up}, {.3f, f * up * 1.06f}, {.45f, f * up * r.range(.86f, 1)}, {.7f, f * up * .96f}, {1, f * .55f}};
    u.amp = {{0, .3f}, {.05f, 1}, {.65f, .9f}, {.85f, .5f}, {1, .02f}};
    char a = r.chance(.6f) ? 'a' : 'A'; u.vowels = {{0.f, 'w'}, {.08f, a}, {.5f, r.chance(.5f) ? 'A' : 'a'}, {.8f, a}, {1.f, 'w'}};
    u.effort = 1; u.rough = r.range(.5f, .9f); u.breath = .25f; return u;
}
static Utter vDeath(Rand& r) {
    Utter u; u.dur = r.range(.9f, 1.5f); float f = r.range(190, 260);
    u.f0 = {{0, f}, {.12f, f * 1.35f}, {.4f, f * .85f}, {.75f, f * .5f}, {1, f * .36f}};
    u.amp = {{0, .4f}, {.06f, 1}, {.35f, .7f}, {.7f, .35f}, {1, .02f}};
    u.vowels = {{0.f, 'a'}, {.3f, 'w'}, {.7f, 'o'}, {1.f, 'u'}};
    u.effort = .72f; u.rough = r.range(.25f, .5f); u.breath = .4f; u.gurgle = r.chance(.5f) ? r.range(.2f, .5f) : 0; return u;
}
static Utter vGurgle(Rand& r) {
    Utter u; u.dur = r.range(1.0f, 1.7f); float f = r.range(95, 135);
    u.f0 = {{0, f * 1.4f}, {.2f, f}, {.6f, f * .9f}, {1, f * .6f}};
    u.amp = {{0, .5f}, {.1f, 1}, {.35f, .5f}, {.5f, .8f}, {.75f, .35f}, {1, .02f}};
    u.vowels = {{0.f, 'w'}, {.3f, 'o'}, {.6f, 'u'}, {1.f, 'm'}}; u.effort = .5f; u.rough = .5f; u.breath = .6f; u.gurgle = 1; return u;
}
static Utter vWarcry(Rand& r) {
    Utter u; u.dur = r.range(.75f, 1.3f); float f = r.range(165, 225);
    u.f0 = {{0, f * .8f}, {.15f, f * 1.3f}, {.6f, f * r.range(1.35f, 1.6f)}, {.85f, f * 1.3f}, {1, f * .7f}};
    u.amp = {{0, .2f}, {.1f, .9f}, {.6f, 1}, {.85f, .7f}, {1, .02f}};
    u.vowels = {{0.f, 'o'}, {.18f, 'a'}, {.7f, r.chance(.5f) ? 'a' : 'A'}, {1.f, 'w'}}; u.effort = .9f; u.rough = r.range(.4f, .65f); u.breath = .22f; return u;
}
static Utter vRoar(Rand& r) {
    Utter u; u.dur = r.range(1.7f, 2.4f); float f = r.range(62, 80);
    u.f0 = {{0, f * .8f}, {.15f, f * 1.5f}, {.4f, f * 1.85f}, {.7f, f * 1.5f}, {1, f * .65f}};
    u.amp = {{0, .15f}, {.12f, .9f}, {.45f, 1}, {.75f, .7f}, {1, .02f}};
    u.vowels = {{0.f, 'u'}, {.2f, 'o'}, {.45f, 'a'}, {.8f, 'w'}, {1.f, 'u'}}; u.effort = 1; u.rough = .95f; u.breath = .45f; u.tract = 1.28f; return u;
}

// ---- crowd ----
static Buf shout(Rand& r, char v0, char v1, float f0, float rise, float dur, float effort) {
    Utter u; u.dur = dur; u.f0 = {{0, f0}, {.3f, f0 * rise}, {.7f, f0 * rise * r.range(.9f, 1.08f)}, {1, f0 * .8f}};
    u.amp = {{0, .1f}, {.12f, 1}, {.7f, .8f}, {1, 0}}; u.vowels = {{0.f, v0}, {.2f, v1}, {.8f, v1}, {1.f, 'w'}};
    u.effort = effort; u.rough = r.range(0, .3f); u.breath = .3f; u.tract = r.range(.85f, 1.1f); return speak(u, r, 24000);
}
static Buf cheer(Rand& r, float dur, int people, float onset, bool whistles) {
    Buf b(dur, 24000); std::vector<Buf> v;
    for (int k = 0; k < 9; k++) v.push_back(shout(r, r.chance(.4f) ? 'i' : 'o', r.chance(.6f) ? 'a' : 'A', r.expRange(130, 330), r.range(1.2f, 1.6f), r.range(.6f, 1.3f), r.range(.6f, .85f)));
    for (int k = 0; k < people; k++) {
        float t = onset * std::fabs(r.gauss()) + (r.chance(.4f) ? r.range(0, dur * .45f) : 0), far = r.expRange(.25f, 1);
        mixIn(b, v[r.i(9)], t, far * (1 - .5f * t / dur), r.range(.82f, 1.25f));
    }
    if (whistles) for (int k = 0; k < 3; k++) {
        float t = r.range(.15f, dur * .5f), f = r.range(1700, 2500), ph = 0; int s = b.at(t), n = (int)(r.range(.25f, .5f) * b.sr);
        for (int i = 0; i < n && s + i < b.n(); i++) { float u = (float)i / n; ph += TAU * f * (1 + .35f * std::sin(3.14f * u * 1.4f)) / b.sr; b.d[s + i] += (std::sin(ph) + .1f * r.n()) * std::sin(3.1416f * u) * .5f; }
    }
    filter(b, HP, 160); filter(b, LP, 5200); 
    float n = (float)b.n(); for (int i = 0; i < b.n(); i++) b.d[i] *= clampf((n - i) / (n * .55f), 0, 1);
    return b;
}
static Buf crowdLoop(Rand& r) {
    Buf b(11, 24000); std::vector<Buf> v;
    for (int k = 0; k < 12; k++) {          // people talking: syllables with speech melody
        Utter u; u.dur = r.range(1.4f, 2.4f); float f = r.expRange(95, 210); int syl = (int)(u.dur * 4.5f); const char* vv = "aoeiuAw";
        for (int s = 0; s <= syl; s++) { float t = (float)s / syl; u.f0.push_back({t, f * r.range(.85f, 1.3f) * (1.1f - .25f * t)}); u.vowels.push_back({t, vv[r.i(7)]}); u.amp.push_back({t, s == syl ? 0.f : r.range(.4f, 1)}); if (s < syl) u.amp.push_back({t + .6f / syl, r.range(0, .25f)}); }
        u.effort = r.range(.3f, .6f); u.breath = .3f; u.tract = r.range(.88f, 1.1f); v.push_back(speak(u, r, 24000));
    }
    for (int k = 0; k < 95; k++) mixWrap(b, v[r.i(12)], r.u() * 11, r.expRange(.12f, 1), r.range(.8f, 1.22f));
    filter(b, LP, 2400, .707f, true); filter(b, HP, 140, .707f, true);
    return b;
}

// ---- music-like one-shots (in D; the mixer transposes them to the key of the run) ----
static void horn(Buf& b, float t, float dur, float hz, float gain, Rand& r) {
    Saw a, c; Svf f; OnePole nz; nz.set(1500, b.sr); int s = b.at(t), N = (int)(dur * b.sr); float wob = r.range(0, 6);
    for (int i = 0; i < N && s + i < b.n(); i++) {
        float T = i / b.sr, e = std::min(1.f, T / .09f) * clampf((N - i) / (.18f * b.sr), 0, 1), swell = .55f + .45f * std::sin(3.1416f * std::min(1.f, T / dur + .12f));
        float hzz = hz * (1 - .16f * std::exp(-T * 17)) * (1 + .004f * std::sin(wob + T * 27) * std::min(1.f, T));
        if ((i & 15) == 0) f.set(280 + 2300 * e * swell * swell, 1.1f, b.sr);
        float x = a.tick(hzz / b.sr) + .5f * c.tick(hzz * 1.004f / b.sr) + nz.lp(r.n()) * .5f;
        b.d[s + i] += sat(f.lp(x) * 1.7f) * e * swell * gain;
    }
}
static void choir(Buf& b, float t, float dur, std::initializer_list<float> notes, char v0, char v1, float effort, float gain, Rand& r) {
    for (float m : notes) for (int k = 0; k < 2; k++) {
        Utter u; u.dur = dur * r.range(.94f, 1.02f); float f = midiHz(m + r.range(-.14f, .14f)); u.f0 = {{0, f * .96f}, {.08f, f}, {1, f * .995f}};
        u.amp = {{0, 0}, {.12f, 1}, {.7f, .8f}, {1, 0}}; u.vowels = {{0.f, v0}, {.3f, v1}, {1.f, v0}}; u.effort = effort; u.breath = .15f; u.tract = r.range(.96f, 1.12f);
        mixIn(b, speak(u, r, 24000), t + r.range(0, .04f), gain);
    }
}
static void churchBell(Buf& b, float t, float prime, float len, float gain, Rand& r) {
    ring(b, t, {{prime * .5f, .75f, len}, {prime * .5f + .5f, .4f, len}, {prime, .7f, len * .6f}, {prime + .9f, .4f, len * .6f}, {prime * 1.19f, .85f, len * .52f}, {prime * 1.19f + 1.1f, .4f, len * .5f},
                {prime * 1.5f, .3f, len * .3f}, {prime * 2, .95f, len * .34f}, {prime * 2.01f, .4f, len * .3f}, {prime * 2.51f, .4f, len * .2f}, {prime * 2.66f, .35f, len * .18f}, {prime * 3.01f, .5f, len * .17f},
                {prime * 4.17f, .35f, len * .11f}, {prime * 5.43f, .28f, len * .08f}, {prime * 6.8f, .2f, len * .06f}, {prime * 8.2f, .15f, len * .04f}}, gain * .3f, r);
    hiss(b, t, .05f, BP, 1700, 900, 1, .0002f, .01f, gain * .35f, r);
}
static void bigDrum(Buf& b, float t, float f, float gain, Rand& r) {
    skin(b, t, f, .75f, gain, 1.1f, r); hiss(b, t, .09f, LP, 1500, 260, .8f, .0006f, .02f, gain * .9f, r); hiss(b, t, .02f, BP, 2300, 1700, .9f, .0001f, .004f, gain * .5f, r);
}

Buf renderSfx(Sfx id, int v) {
    Rand r(id * 131u + v * 7u + 977u);
    Buf b; bool loop = false;
    switch (id) {
    case S_UI_HOVER: b = Buf(.08f); woodKnock(b, 0, r.range(1150, 1300), .035f, 1, r); break;
    case S_UI_CLICK: b = Buf(.16f); woodKnock(b, 0, r.range(520, 600), .07f, 1, r); hiss(b, .012f, .05f, BP, 3200, 2200, 1.2f, .004f, .012f, .35f, r); break;
    case S_UI_DENY: b = Buf(.32f); woodKnock(b, 0, 210, .1f, 1, r); woodKnock(b, .1f, 165, .13f, 1, r); thump(b, .1f, 120, 80, .02f, .15f, .6f); break;
    case S_UI_BUY: case S_GOLD: {
        b = Buf(.7f); int n = id == S_UI_BUY ? 5 : 2 + v % 3; float t = 0;
        for (int k = 0; k < n; k++) { float f = r.range(2700, 3500); ring(b, t, {{f, 1, .3f}, {f * 1.51f, .7f, .22f}, {f * 2.18f, .5f, .15f}, {f * 2.93f, .3f, .1f}}, r.range(.3f, .6f), r); hiss(b, t, .008f, HP, 4000, 4000, .7f, 0, .001f, .5f, r); t += r.range(.035f, .1f); }
        if (id == S_UI_BUY) woodKnock(b, t + .02f, 330, .08f, .9f, r); break; }
    case S_UI_START: b = Buf(2.2f); bigDrum(b, 0, 55, 1, r); plate(b, 0, 210, 1.8f, .85f, .16f, 12, r); horn(b, .05f, 1.5f, midiHz(50), .22f, r); break;

    case S_WHOOSH_DAGGER: b = whoosh(r, r.range(.13f, .19f), r.range(2300, 3300), .7f, .02f); break;
    case S_WHOOSH_SWORD: b = whoosh(r, r.range(.22f, .32f), r.range(950, 1500), 1, .12f); break;
    case S_WHOOSH_GREAT: b = whoosh(r, r.range(.36f, .52f), r.range(420, 640), 1.4f, .7f); break;
    case S_WHOOSH_BLUNT: b = whoosh(r, r.range(.3f, .45f), r.range(260, 400), 2.1f, 1); break;
    case S_WHOOSH_CHAIN: b = whoosh(r, .5f, r.range(400, 520), 1.6f, .6f); chainRattle(b, .02f, .42f, 16, .16f, r); break;

    case S_SLICE_LIGHT: b = Buf(.32f); sliceEdge(b, 0, r.range(.05f, .09f), 1, r); wetBody(b, .006f, .7f, .55f, r); squelch(b, .02f, .2f, 500, 2600, 80, .05f, .7f, r); droplets(b, .06f, .2f, 4, .2f, r); break;
    case S_SLICE_DEEP: b = Buf(.55f); sliceEdge(b, 0, r.range(.08f, .13f), .9f, r); wetBody(b, .01f, 1.05f, 1, r); squelch(b, .02f, .42f, 280, 2000, 65, .12f, 1.1f, r); droplets(b, .1f, .35f, 8, .25f, r); break;
    case S_STAB: b = Buf(.5f); wetBody(b, 0, .85f, 1, r); hiss(b, 0, .03f, BP, 3800, 1800, 1.4f, .001f, .008f, .8f, r); squelch(b, .015f, .1f, 350, 1500, 90, .05f, .9f, r);
        squelch(b, .17f + r.range(0, .05f), .2f, 500, 2400, 90, .07f, .8f, r); break;               // in ... and out
    case S_BONE_CHOP: b = Buf(.45f); sliceEdge(b, 0, .04f, .5f, r); wetBody(b, 0, .95f, 1, r); snaps(b, .003f, .035f, 5, 1000, 3800, 1.3f, r);
        ring(b, .003f, {{r.range(430, 560), 1, .055f}, {r.range(1000, 1250), .7f, .035f}, {r.range(1900, 2300), .5f, .02f}}, .9f, r); squelch(b, .03f, .3f, 300, 1700, 55, .09f, .6f, r); break;
    case S_BONE_BREAK: b = Buf(.5f); snaps(b, 0, .11f, 11, 750, 3200, 1.5f, r); snaps(b, .05f + r.range(0, .05f), .09f, 6, 600, 2400, 1, r); thump(b, 0, 230, 90, .012f, .12f, 1, 1.5f);
        ring(b, 0, {{r.range(300, 400), 1, .07f}, {r.range(690, 860), .8f, .05f}}, .9f, r); squelch(b, .06f, .25f, 250, 1200, 40, .1f, .45f, r); break;
    case S_BLUNT: b = Buf(.35f); thump(b, 0, r.range(150, 185), r.range(52, 66), .022f, .2f, 1.3f, 2); hiss(b, 0, .08f, LP, 1500, 260, .8f, .0006f, .016f, 1.5f, r); squelch(b, .015f, .12f, 200, 900, 50, .05f, .4f, r); break;
    case S_SKULL: b = Buf(.95f); snaps(b, 0, .06f, 10, 800, 2900, 1.4f, r); ring(b, 0, {{r.range(430, 520), 1.2f, .085f}, {r.range(860, 980), .8f, .06f}, {r.range(1500, 1700), .5f, .04f}}, 1.1f, r);
        thump(b, 0, 190, 70, .018f, .18f, 1.2f, 2); squelch(b, .02f, .4f, 280, 1500, 70, .12f, 1.2f, r); droplets(b, .12f, .7f, 14, .32f, r); break;
    case S_DISMEMBER: b = dismember(r, 1); break;
    case S_BISECT: { b = Buf(2.0f); Buf d = dismember(r, 1.3f); mixIn(b, d, 0, 1, .88f); snaps(b, .03f, .1f, 8, 500, 2000, .9f, r); squelch(b, .35f, 1.5f, 170, 950, 40, .5f, .75f, r); thump(b, .62f, 120, 48, .02f, .25f, .8f, 1.6f); break; }
    case S_DECAP: { b = Buf(1.5f); Buf d = dismember(r, 1); mixIn(b, d, 0, 1, 1.08f); hiss(b, .1f, .9f, BP, 2600, 1500, 1.2f, .05f, .3f, .3f, r); squelch(b, .15f, 1.1f, 400, 2400, 60, .35f, .5f, r); break; }
    case S_GUTS: b = Buf(2.1f, 32000); squelch(b, 0, 1.9f, 170, 1150, 42, .75f, 1, r); squelch(b, .12f, 1.5f, 450, 2300, 26, .6f, .4f, r);
        for (int k = 0; k < 5; k++) { float t = .25f + k * r.range(.2f, .33f); thump(b, t, 140, 65, .015f, .11f, .5f, 1.5f); hiss(b, t, .05f, LP, 1400, 500, .8f, .001f, .012f, .6f, r); } break;
    case S_PATTER: b = Buf(1.1f); droplets(b, 0, .95f, 34, 1, r); break;
    case S_SPURT: { b = Buf(1.2f, 32000); for (int k = 0; k < 3; k++) { float t = k * r.range(.3f, .36f); hiss(b, t, .3f, BP, 3400, 1400, .9f, .025f, .08f, .8f * (1 - k * .25f), r); squelch(b, t, .28f, 600, 2600, 70, .1f, .5f * (1 - k * .25f), r); } droplets(b, .15f, 1, 22, .5f, r); break; }
    case S_LIMB_FLOP: b = Buf(.55f); thump(b, 0, 150, 62, .015f, .13f, 1.1f, 1.7f); hiss(b, 0, .05f, LP, 2200, 500, .8f, .0005f, .012f, 1.2f, r); squelch(b, .005f, .16f, 260, 1500, 60, .06f, .8f, r); thump(b, r.range(.13f, .19f), 130, 60, .012f, .09f, .5f, 1.5f); droplets(b, .03f, .4f, 7, .3f, r); break;

    case S_PLATE_HIT: b = Buf(1.0f); plateHit(b, 0, r.range(330, 520), r.range(.4f, .75f), 1, r); break;
    case S_MAIL_HIT: b = Buf(.5f); thump(b, 0, 190, 85, .012f, .09f, .8f, 1.4f); hiss(b, 0, .04f, LP, 2600, 900, .8f, .0003f, .009f, .8f, r); mailRings(b, 0, .22f, 46, 1, r); break;
    case S_LEATHER_HIT: b = Buf(.3f); thump(b, 0, 230, 105, .012f, .1f, 1, 1.5f); hiss(b, 0, .06f, BP, 1500, 600, .7f, .0004f, .012f, 1.6f, r); creak(b, .03f, .12f, 90, 50, 700, .12f, r); break;
    case S_ARMOR_DENT: { b = Buf(1.0f); float f = r.range(210, 300); plateHit(b, 0, f, .35f, 1.3f, r); plate(b, .018f, f * .87f, .28f, .85f, .22f, 11, r);     // buckling: the pitch gives way
        creak(b, .02f, .16f, 190, 70, 950, .22f, r); snaps(b, .01f, .05f, 5, 1500, 4200, .4f, r); waveshape(b, 2.2f); break; }
    case S_ARMOR_BREAK: b = Buf(1.9f); plateHit(b, 0, r.range(190, 250), .5f, 1.5f, r); snaps(b, 0, .08f, 9, 1200, 5000, .9f, r); hiss(b, 0, .25f, BP, 5200, 2300, .8f, .001f, .05f, .6f, r); waveshape(b, 1.8f);
        clatter(b, .3f + r.range(0, .08f), .16f, 6, r.range(520, 680), .45f, .6f, true, r); clatter(b, .42f, .2f, 5, r.range(760, 980), .4f, .4f, true, r); mailRings(b, .3f, .9f, 26, .4f, r); break;

    case S_CLASH_LIGHT: b = clash(r, false); break;
    case S_CLASH_HEAVY: b = clash(r, true); break;
    case S_CLASH_WOOD: b = Buf(.5f); woodKnock(b, 0, r.range(340, 520), .12f, 1.2f, r); strike(b, 0, .3f, 1, r); bar(b, 0, r.range(700, 950), .35f, .8f, .12f, 5, r); thump(b, 0, 200, 110, .01f, .09f, .7f); break;
    case S_SCRAPE: { b = Buf(.6f); hiss(b, 0, .45f, BP, r.range(3200, 4200), r.range(5200, 7200), 9, .04f, .2f, 1, r); hiss(b, 0, .4f, BP, r.range(1900, 2500), r.range(2900, 3600), 11, .03f, .18f, .8f, r); bar(b, .01f, r.range(900, 1200), .5f, .9f, .1f, 6, r); break; }
    case S_BLOCK_WOOD: b = Buf(.55f); woodKnock(b, 0, r.range(150, 205), .2f, 1.4f, r); woodKnock(b, .002f, r.range(330, 420), .1f, .7f, r); thump(b, 0, 180, 72, .015f, .18f, 1.2f, 1.8f); strike(b, 0, .35f, .7f, r); mailRings(b, .03f, .15f, 5, .3f, r); break;
    case S_BLOCK_METAL: b = Buf(1.5f); strike(b, 0, 1, .8f, r); plate(b, 0, r.range(230, 300), r.range(.9f, 1.3f), .88f, .24f, 14, r); thump(b, 0, 190, 85, .013f, .16f, 1, 1.6f); waveshape(b, 1.4f); break;
    case S_HIT_STONE: b = Buf(.8f); strike(b, 0, 1, 1.2f, r); bar(b, 0, r.range(620, 980), r.range(.25f, .5f), .82f, .24f, 6, r); hiss(b, .002f, .12f, BP, 2600, 1300, .8f, .001f, .025f, .7f, r);
        for (int k = 0; k < 7; k++) hiss(b, .03f + r.u() * .35f, .008f, BP, r.expRange(2000, 6000), 2000, 2, 0, .0015f, r.range(.1f, .4f), r); break;      // grit
    case S_HIT_WOOD: b = Buf(.4f); woodKnock(b, 0, r.range(190, 280), .14f, 1.2f, r); thump(b, 0, 170, 80, .012f, .12f, .9f, 1.5f); snaps(b, .005f, .06f, 4, 900, 2600, .35f, r); break;
    case S_WEAPON_DROP: b = Buf(1.3f); clatter(b, 0, r.range(.13f, .2f), 7, r.range(620, 900), .55f, 1, false, r); break;
    case S_WEAPON_BREAK: b = Buf(1.7f); strike(b, 0, 1.5f, 1, r); snaps(b, 0, .03f, 4, 1800, 5200, 1, r); bar(b, 0, r.range(900, 1150), .9f, .9f, .35f, 7, r); bar(b, .001f, r.range(1350, 1700), .7f, .9f, .3f, 6, r); thump(b, 0, 260, 100, .01f, .12f, .9f, 1.5f); clatter(b, .38f, .17f, 6, 1300, .4f, .45f, false, r); break;

    case S_STEP_LIGHT: b = Buf(.2f); thump(b, 0, 150, 80, .01f, .05f, .8f); hiss(b, 0, .05f, BP, r.range(700, 1100), 500, .8f, .001f, .01f, 1, r); hiss(b, r.range(.03f, .05f), .07f, BP, r.range(2200, 3400), 1800, .8f, .012f, .018f, .4f, r); break;
    case S_STEP_HEAVY: b = Buf(.4f); thump(b, 0, 105, 44, .02f, .18f, 1.4f, 1.8f); hiss(b, 0, .08f, LP, 900, 250, .8f, .001f, .02f, 1, r); hiss(b, .04f, .12f, BP, 2000, 1200, .7f, .02f, .03f, .25f, r); break;
    case S_STEP_ARMOR: b = Buf(.4f); thump(b, 0, 140, 70, .012f, .07f, .8f); hiss(b, 0, .05f, BP, 900, 500, .8f, .001f, .01f, .8f, r); mailRings(b, 0, .13f, 11, .35f, r); plate(b, .01f, r.range(700, 1000), .09f, .8f, .07f, 6, r); break;
    case S_JUMP: b = Buf(.25f, 32000); hiss(b, 0, .2f, BP, 700, 1700, .9f, .05f, .05f, 1, r); thump(b, 0, 130, 80, .01f, .05f, .4f); break;
    case S_LAND: b = Buf(.35f); thump(b, 0, 130, 55, .015f, .14f, 1.3f, 1.6f); hiss(b, 0, .07f, LP, 1500, 400, .8f, .001f, .015f, 1.1f, r); hiss(b, .03f, .12f, BP, 2600, 1500, .7f, .015f, .03f, .3f, r); break;
    case S_BODYFALL: case S_BODYFALL_ARMOR: { b = Buf(id == S_BODYFALL ? .8f : 1.3f); float t = 0;
        for (int k = 0; k < 4; k++) { float g = k == 0 ? .8f : k == 1 ? 1.2f : r.range(.25f, .6f); thump(b, t, r.range(110, 140), r.range(44, 58), .018f, .17f, g, 1.8f); hiss(b, t, .09f, LP, 1300, 300, .8f, .001f, .02f, g, r); if (id == S_BODYFALL_ARMOR) { plate(b, t + .004f, r.range(300, 620), .32f, .84f, .16f * g, 11, r); mailRings(b, t, .15f, 12, .35f * g, r); hiss(b, t, .01f, HP, 2500, 2500, .7f, 0, .0015f, g * .5f, r); } t += r.range(.06f, .17f); }
        hiss(b, .05f, .3f, BP, 1500, 700, .7f, .05f, .08f, .3f, r); break; }
    case S_KICK: b = Buf(.35f); thump(b, .02f, 170, 58, .02f, .19f, 1.4f, 2); hiss(b, 0, .05f, BP, 900, 1600, .9f, .015f, .02f, .5f, r); hiss(b, .02f, .06f, LP, 2200, 500, .8f, .0004f, .012f, 1.3f, r); break;

    case S_BOW_CREAK: b = Buf(1.1f); creak(b, 0, 1, 34, 95, r.range(420, 560), .8f, r); hiss(b, 0, 1, BP, 1200, 2100, 1.2f, .3f, .4f, .06f, r); break;
    case S_BOW_RELEASE: b = Buf(.6f); hiss(b, 0, .02f, BP, 3000, 1800, .8f, .0002f, .005f, 1.1f, r); { float f = r.range(105, 135); ring(b, 0, {{f, 1, .3f}, {f * 2.01f, .7f, .22f}, {f * 3.03f, .5f, .15f}, {f * 4.07f, .35f, .1f}, {f * 5.1f, .25f, .08f}}, .6f, r); }
        woodKnock(b, .004f, r.range(300, 380), .07f, .8f, r); hiss(b, .01f, .22f, BP, 3600, 1500, 1.5f, .01f, .06f, .5f, r); break;
    case S_CROSSBOW: b = Buf(.6f); woodKnock(b, 0, r.range(210, 260), .11f, 1.4f, r); thump(b, 0, 200, 85, .012f, .13f, 1, 1.7f); strike(b, 0, .6f, 1, r); bar(b, .006f, r.range(480, 600), .3f, .8f, .2f, 5, r); hiss(b, .01f, .2f, BP, 4200, 1700, 1.4f, .006f, .05f, .5f, r); break;
    case S_ARROW_FLY: { b = Buf(1, 32000); loop = true; Svf a, c; float f = r.range(1900, 2300); a.set(f, 7, b.sr); c.set(f * 1.9f, 4, b.sr); std::vector<float> nz(b.d.size()); for (float& x : nz) x = r.n();
        for (int pass = 0; pass < 2; pass++) for (int i = 0; i < b.n(); i++) { float w = .75f + .25f * std::sin(TAU * 23 * i / b.sr); b.d[i] = (a.bp(nz[i]) + .5f * c.bp(nz[i])) * w; } break; }
    case S_ARROW_FLESH: b = Buf(.4f); hiss(b, 0, .02f, BP, 2600, 1400, .9f, .0003f, .005f, 1.1f, r); wetBody(b, 0, .75f, 1.1f, r); squelch(b, .01f, .13f, 400, 1700, 80, .05f, .7f, r); { float f = r.range(75, 100); ring(b, .005f, {{f * 2, .3f, .16f}, {f * 5.4f, .25f, .1f}}, .8f, r); } break;
    case S_ARROW_HARD: b = Buf(.5f); strike(b, 0, .9f, 1.1f, r); woodKnock(b, 0, r.range(380, 480), .07f, 1, r); bar(b, 0, r.range(1500, 2100), .18f, .8f, .2f, 4, r); { float f = r.range(190, 250); for (int k = 0; k < 6; k++) woodKnock(b, .03f + k * .028f, f, .02f, .35f * std::pow(.7f, (float)k), r); } break;      // the shaft shivers
    case S_FIRE_LOOP: { b = Buf(3.5f, 32000); loop = true; Buf t(4.2f, 32000); hiss(t, 0, 4.2f, LP, 260, 260, .8f, .001f, 99, .8f, r); hiss(t, 0, 4.2f, BP, 700, 700, .7f, .001f, 99, .18f, r);
        OnePole fl; fl.set(7, b.sr); for (float& x : t.d) x *= std::max(.2f, 1 + 14 * fl.lp(r.n()));
        int n = b.n(), x = (int)(.7f * b.sr); for (int i = 0; i < n; i++) b.d[i] = i < x ? t.d[i] * std::sqrt((float)i / x) + t.d[n + i] * std::sqrt(1 - (float)i / x) : t.d[i];
        for (int k = 0; k < 60; k++) { Buf c(.05f, 32000); snaps(c, 0, .02f, 1 + r.i(3), 1200, 4500, r.expRange(.08f, .9f), r); mixWrap(b, c, r.u() * 3.5f, 1, 1); } break; }
    case S_IGNITE: b = Buf(1.0f, 32000); hiss(b, 0, .9f, LP, 300, 1600, .8f, .07f, .2f, 1.3f, r); hiss(b, 0, .9f, BP, 900, 350, .8f, .04f, .25f, .6f, r); thump(b, 0, 90, 45, .04f, .3f, .7f); snaps(b, .1f, .7f, 14, 1200, 4000, .3f, r); break;
    case S_EXPLOSION: b = Buf(2.6f, 32000); thump(b, 0, 120, 30, .06f, .9f, 1.6f, 2.5f); hiss(b, 0, 2.3f, LP, 3800, 130, .8f, .001f, .3f, 1.9f, r); hiss(b, 0, .1f, HP, 1500, 1500, .7f, .0003f, .012f, 1.1f, r); hiss(b, .05f, 2.4f, LP, 160, 60, .8f, .05f, .6f, 1.2f, r); waveshape(b, 2.4f);
        for (int k = 0; k < 26; k++) hiss(b, .25f + 1.6f * std::pow(r.u(), 1.5f), .02f, BP, r.expRange(700, 4200), 700, 1.8f, 0, .004f, r.range(.05f, .3f), r); break;
    case S_PICKUP: b = Buf(.4f); hiss(b, 0, .12f, BP, 900, 2000, .9f, .03f, .04f, .8f, r); mailRings(b, .06f, .1f, 8, .5f, r); woodKnock(b, .08f, 420, .06f, .7f, r); break;
    case S_REVIVE: b = Buf(2.2f, 32000); { hiss(b, 0, .8f, BP, 500, 2600, 1, .5f, .1f, .6f, r); choir(b, .35f, 1.6f, {50, 57, 62, 66}, 'o', 'a', .45f, .28f, r); bigDrum(b, .5f, 60, .8f, r); } break;

    case S_HEARTBEAT: b = Buf(.55f); thump(b, 0, 78, 46, .02f, .15f, 1, 1.6f); thump(b, .21f, 92, 52, .018f, .11f, .7f, 1.5f); hiss(b, 0, .05f, LP, 300, 120, .8f, .002f, .014f, .8f, r); break;
    case S_SLOWMO: b = Buf(1.1f, 32000); thump(b, 0, 150, 34, .16f, .95f, 1, 1.8f); hiss(b, 0, .9f, LP, 1500, 90, 1.6f, .02f, .22f, 1, r); break;

    case S_GRUNT: b = speak(vGrunt(r), r); break;
    case S_PAIN: b = speak(vPain(r), r); break;
    case S_SCREAM: b = speak(vScream(r), r); break;
    case S_DEATH: b = speak(vDeath(r), r); break;
    case S_GURGLE: { b = speak(vGurgle(r), r); squelch(b, 0, b.sec() - .1f, 250, 900, 28, .7f, .12f, r); break; }
    case S_WARCRY: b = speak(vWarcry(r), r); break;
    case S_CACKLE: { b = Buf(1.5f, 32000); int n = 5 + r.i(3); float t = 0, f = r.range(260, 330);
        for (int k = 0; k < n; k++) { Utter u; u.dur = r.range(.09f, .13f); float g = f * (1.35f - .09f * k) * r.range(.95f, 1.08f); u.f0 = {{0, g * 1.15f}, {1, g * .8f}}; u.amp = {{0, .2f}, {.2f, 1}, {1, 0}}; u.vowels = {{0.f, 'A'}, {1.f, 'e'}}; u.effort = .8f; u.rough = .4f; u.breath = .5f; mixIn(b, speak(u, r), t, 1 - .08f * k); t += u.dur + r.range(.04f, .07f); } break; }
    case S_ROAR: { Rand r2 = r; b = speak(vRoar(r), r); b.d.resize((size_t)(b.n() / .72f)); Buf low(b.sec(), b.sr), again = speak(vRoar(r2), r); mixIn(low, again, 0, .7f, .72f); for (int i = 0; i < b.n(); i++) b.d[i] += low.d[i]; hiss(b, .05f, b.sec() * .8f, BP, 500, 900, .7f, .2f, .5f, .2f, r); for (float& x : b.d) x *= .6f; waveshape(b, 1.5f); filter(b, LP, 6500); break; }

    case S_CROWD_LOOP: b = crowdLoop(r); loop = true; break;
    case S_CHEER: b = cheer(r, v < 2 ? 2.2f : 3.2f, v < 2 ? 45 : 80, .16f, v >= 1); break;
    case S_GASP: { b = Buf(1.4f, 24000); std::vector<Buf> s; for (int k = 0; k < 7; k++) s.push_back(shout(r, 'u', 'o', r.expRange(120, 240), .8f, r.range(.5f, .9f), .4f));
        for (int k = 0; k < 45; k++) mixIn(b, s[r.i(7)], .07f + .09f * std::fabs(r.gauss()), r.expRange(.25f, 1), r.range(.85f, 1.2f)); hiss(b, 0, .3f, BP, 1300, 2300, 1, .09f, .07f, 3, r); filter(b, LP, 4200); break; }
    case S_BOO: { b = Buf(2.6f, 24000); std::vector<Buf> s; for (int k = 0; k < 7; k++) s.push_back(shout(r, 'u', 'u', r.expRange(100, 190), .88f, r.range(1.1f, 1.7f), .55f));
        for (int k = 0; k < 40; k++) mixIn(b, s[r.i(7)], .35f * std::fabs(r.gauss()), r.expRange(.25f, 1), r.range(.85f, 1.15f)); filter(b, LP, 3000); break; }

    case S_HORN: b = Buf(2.9f, 32000); if (v == 0) { horn(b, 0, 2.4f, midiHz(50), .6f, r); horn(b, .02f, 2.35f, midiHz(57), .35f, r); horn(b, 0, 2.4f, midiHz(38), .45f, r); } else { horn(b, 0, .5f, midiHz(50), .6f, r); horn(b, .55f, 1.9f, midiHz(57), .55f, r); horn(b, .55f, 1.9f, midiHz(45), .5f, r); } bigDrum(b, 0, 52, .9f, r); break;
    case S_WAVE_CLEAR: b = Buf(3.2f, 32000); { float t[4] = {0, .22f, .44f, .88f}; float m[4] = {57, 60, 62, 64}; for (int k = 0; k < 4; k++) horn(b, t[k], k == 3 ? 1.7f : .24f, midiHz(m[k] - (k == 3 ? 2 : 0)), .5f, r); horn(b, .88f, 1.7f, midiHz(57), .35f, r); horn(b, .88f, 1.7f, midiHz(50), .4f, r); bigDrum(b, 0, 55, .7f, r); bigDrum(b, .88f, 55, 1, r); choir(b, .86f, 1.9f, {50, 57}, 'o', 'a', .5f, .2f, r); } break;
    case S_BOSS_HIT: b = Buf(4.2f, 32000); bigDrum(b, 0, 42, 1.5f, r); bigDrum(b, .012f, 47, 1.2f, r); plate(b, 0, 96, 3.2f, .92f, .22f, 14, r); horn(b, .02f, 2.8f, midiHz(38), .6f, r); horn(b, .02f, 2.8f, midiHz(39), .4f, r); horn(b, .02f, 2.6f, midiHz(26), .5f, r); choir(b, .05f, 3, {38, 45, 51}, 'o', 'a', .8f, .3f, r); break;
    case S_PLAYER_DOWN: b = Buf(2.6f, 32000); bigDrum(b, 0, 46, 1.2f, r); choir(b, .02f, 2.2f, {50, 53, 44}, 'a', 'o', .6f, .32f, r); churchBell(b, 0, 146.8f, 3, .5f, r); break;
    case S_GAME_OVER: b = Buf(6.5f, 24000); churchBell(b, 0, 146.83f, 7, 1, r); bigDrum(b, 0, 44, 1, r); choir(b, .5f, 2.2f, {50, 53, 57}, 'o', 'a', .45f, .26f, r); choir(b, 2.5f, 1.8f, {48, 52, 55}, 'a', 'o', .4f, .24f, r); choir(b, 4.1f, 2.3f, {38, 45, 50}, 'o', 'u', .35f, .3f, r); bigDrum(b, 4.1f, 42, .9f, r); break;
    case S_VICTORY: b = Buf(6.5f, 24000); { float t[7] = {0, .3f, .6f, .75f, .9f, 1.5f, 2.1f}, m[7] = {50, 57, 62, 64, 66, 64, 69}; for (int k = 0; k < 7; k++) { horn(b, t[k], k == 6 ? 3.2f : .4f, midiHz(m[k]), .42f, r); if (k % 2 == 0) bigDrum(b, t[k], 55, .8f, r); }
        horn(b, 2.1f, 3.2f, midiHz(62), .35f, r); horn(b, 2.1f, 3.2f, midiHz(50), .35f, r); choir(b, 2.1f, 3.8f, {50, 57, 62, 66}, 'o', 'a', .7f, .22f, r); churchBell(b, 2.1f, 293.7f, 5, .5f, r); Buf c = cheer(r, 4, 60, .3f, true); mixIn(b, c, 2.2f, .12f); } break;

    case S_DRUM_BIG: b = Buf(1.3f, 32000); bigDrum(b, 0, r.range(49, 52), 1, r); room(b, 1.2f, .25f); break;
    case S_DRUM_DOUM: b = Buf(.6f, 32000); skin(b, 0, r.range(84, 90), .34f, 1, .5f, r); hiss(b, 0, .03f, BP, 900, 600, .8f, .0005f, .008f, .8f, r); break;
    case S_DRUM_TEK: b = Buf(.25f); skin(b, 0, r.range(235, 265), .09f, .5f, .15f, r); hiss(b, 0, .04f, BP, r.range(2600, 3400), 2200, .9f, .0002f, .007f, 1.3f, r); break;
    case S_DRUM_RATTLE: b = Buf(.22f); for (int k = 0; k < 9; k++) { float t = .05f * r.u(); ring(b, t, {{r.expRange(1900, 4800), 1, .018f}}, .35f, r); hiss(b, t, .01f, HP, 3500, 3500, .7f, 0, .0016f, .5f, r); } break;
    case S_DRUM_ANVIL: b = Buf(1.2f); strike(b, 0, .8f, 1.2f, r); bar(b, 0, r.range(870, 885), .8f, .85f, .35f, 6, r); break;
    case S_DRUM_HUH: { b = Buf(.55f, 24000); for (int k = 0; k < 11; k++) { Utter u; u.dur = r.range(.17f, .25f); float f = r.range(95, 135); u.f0 = {{0, f * 1.35f}, {.3f, f * 1.2f}, {1, f * .75f}}; u.amp = {{0, .3f}, {.12f, 1}, {.5f, .6f}, {1, 0}}; u.vowels = {{0.f, 'w'}, {.3f, 'o'}, {1.f, 'u'}}; u.effort = .85f; u.rough = .35f; u.breath = .7f; u.tract = r.range(.95f, 1.15f); mixIn(b, speak(u, r, 24000), .018f * r.u(), .3f); } break; }
    case S_BELL: b = Buf(7, 24000); churchBell(b, 0, 146.83f, 8, 1, r); break;
    default: b = Buf(.01f); break;
    }
    finish(b, SFX[id].loud, loop);
    return b;
}

int Bank::jobs() { static const int n = [] { int k = 0; for (auto& d : SFX) k += d.variants; return k; }(); return n; }
void Bank::work() {
    // Interface and combat first; long ambiences and stingers last.
    flushDenormals();
    static constexpr int M = MAX_VAR;
    for (int j; !cancel.load() && (j = next.fetch_add(1)) < SFX_COUNT * M;) {
        int v = j / SFX_COUNT, id = j % SFX_COUNT;
        if (v >= SFX[id].variants) continue;
        Buf b = renderSfx((Sfx)id, v);
        Sample& out = s[id][v];
        out.d.resize(b.d.size() + 3); out.sr = b.sr; out.loop = id == S_CROWD_LOOP || id == S_FIRE_LOOP || id == S_ARROW_FLY;
        Rand r(j + 1);
        for (size_t i = 0; i < b.d.size(); i++) out.d[i] = (int16_t)std::lround(clampf(b.d[i] * 32767.f + (r.u() - r.u()) * .5f, -32767, 32767));
        for (int k = 0; k < 3; k++) out.d[b.d.size() + k] = out.loop ? out.d[k] : (int16_t)0;      // guard samples for interpolation
        out.ready.store(true, std::memory_order_release); done.fetch_add(1);
    }
}
const Sample* Bank::get(Sfx id, uint32_t rnd) const {
    int n = SFX[id].variants, o = (int)(rnd % (uint32_t)n);
    for (int k = 0; k < n; k++) { const Sample& x = s[id][(o + k) % n]; if (x.ready.load(std::memory_order_acquire)) return &x; }
    return nullptr;
}
}  // namespace snd
