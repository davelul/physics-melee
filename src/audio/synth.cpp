#include "audio/synth.h"

namespace snd {

void ring(Buf& b, float t, const Mode* m, int n, float gain, Rand& r) {
    int start = b.at(t), end = b.n();
    for (int k = 0; k < n; k++) {
        if (m[k].f > b.sr * .45f || m[k].f < 15) continue;
        float w = TAU * m[k].f / b.sr, dec = std::exp(-6.908f / (m[k].t60 * b.sr));
        float ph = r.range(-.4f, .4f);
        float y1 = std::sin(ph - w), y2 = std::sin(ph - 2 * w), c = 2 * std::cos(w);
        float env = m[k].a * gain, att = 0, attk = 1.f - std::exp(-1.f / (.0002f * b.sr));
        int stop = std::min(end, start + (int)(m[k].t60 * 1.15f * b.sr));
        for (int i = start; i < stop; i++) {
            float y = c * y1 - y2; y2 = y1; y1 = y;
            att += (1 - att) * attk;
            b.d[i] += y * env * att; env *= dec;
        }
    }
}

void hiss(Buf& b, float t, float dur, Band band, float f0, float f1, float q, float attack, float decay, float gain, Rand& r) {
    int start = b.at(t), stop = std::min(b.n(), start + (int)(dur * b.sr));
    if (stop <= start) return;
    Svf f; float N = (float)(stop - start), a = std::max(1.f, attack * b.sr), env = 1, dec = std::exp(-1.f / (std::max(decay, 1e-4f) * b.sr));
    float lr = std::log(f1 / f0), tailN = std::min(N * .25f, .01f * b.sr);
    for (int i = start; i < stop; i++) {
        int k = i - start;
        if ((k & 15) == 0) f.set(f0 * std::exp(lr * k / N), q, b.sr);
        float x = r.n(), y = band == LP ? f.lp(x) : band == BP ? f.bp(x) : f.hp(x);
        float e = k < a ? k / a : (env *= dec);
        if (N - k < tailN) e *= (N - k) / tailN;
        b.d[i] += y * e * gain;
    }
}

void thump(Buf& b, float t, float f0, float f1, float drop, float t60, float gain, float drive) {
    int start = b.at(t), stop = std::min(b.n(), start + (int)(t60 * 1.1f * b.sr));
    float ph = 0, dec = std::exp(-6.908f / (t60 * b.sr)), pd = std::exp(-1.f / (drop * b.sr)), env = 1, p = 1;
    float inv = 1.f / sat(drive), att = 0, ak = 1.f - std::exp(-1.f / (.0008f * b.sr));
    for (int i = start; i < stop; i++) {
        ph += (f1 + (f0 - f1) * p) / b.sr; if (ph > 1) ph -= 1;
        att += (1 - att) * ak;
        b.d[i] += sat(std::sin(TAU * ph) * drive * env) * inv * gain * att;
        env *= dec; p *= pd;
    }
}

void bubble(Buf& b, float t, float f, float rise, float t60, float gain) {
    int start = b.at(t), stop = std::min(b.n(), start + (int)(t60 * 1.1f * b.sr));
    float ph = 0, dec = std::exp(-6.908f / (t60 * b.sr)), env = 1, inc = f / b.sr, g = std::exp(rise / b.sr), at = .0015f * b.sr;
    for (int i = start; i < stop; i++) {
        ph += inc; inc *= g; if (inc > .4f) break;
        float k = (float)(i - start);
        b.d[i] += std::sin(TAU * ph) * env * gain * (k < at ? k / at : 1.f); env *= dec;
        if (ph > 64) ph -= 64;
    }
}

void snaps(Buf& b, float t, float dur, int count, float fLo, float fHi, float gain, Rand& r) {
    for (int k = 0; k < count; k++) {
        float at = k == 0 ? 0 : dur * std::pow(r.u(), 1.6f), g = gain * (k == 0 ? 1.f : r.range(.15f, .75f) * (1.1f - at / dur));
        float f = r.expRange(fLo, fHi), d = r.range(.006f, .03f);
        ring(b, t + at, {{f, 1, d}, {f * r.range(1.5f, 1.9f), .7f, d * .7f}, {f * r.range(2.3f, 3.1f), .5f, d * .5f}}, g * .6f, r);
        hiss(b, t + at, .012f, HP, fLo * 1.5f, fLo * 1.5f, .7f, 0, .0022f, g, r);
    }
}

void squelch(Buf& b, float t, float dur, float fLo, float fHi, float gps, float decay, float gain, Rand& r) {
    int start = b.at(t), stop = std::min(b.n(), start + (int)(dur * b.sr));
    Svf f1, f2, body; body.set(fLo * .8f, .9f, b.sr);
    float c1 = r.expRange(fLo, fHi), c2 = r.expRange(fLo, fHi), t1 = c1, t2 = c2, grain = 0, gt = 0, gdec = .999f, gatt = .05f, env = 0;
    int nextGrain = 0, nextMove = 0; float dcy = decay > 0 ? std::exp(-1.f / (decay * b.sr)) : 1.f, e = 1;
    for (int i = start; i < stop; i++) {
        int k = i - start;
        if (k >= nextGrain) {
            grain = r.range(.35f, 1.f) * (r.chance(.2f) ? 1.5f : 1.f); gt = 1;
            gdec = std::exp(-1.f / (r.expRange(.006f, .035f) * b.sr)); gatt = 1.f - std::exp(-1.f / (r.expRange(.0006f, .006f) * b.sr));
            nextGrain = k + (int)(b.sr / gps * -std::log(std::max(.02f, r.u())));
            if (r.chance(.5f)) bubble(b, (float)i / b.sr, r.expRange(fLo * .9f, fHi * .7f), r.range(-12, 45), r.range(.015f, .06f), gain * e * r.range(.1f, .45f));
        }
        if (k >= nextMove) { t1 = r.expRange(fLo, fHi); t2 = r.expRange(fLo * 1.6f, fHi * 1.8f); nextMove = k + (int)(b.sr * r.range(.012f, .06f)); }
        if ((k & 15) == 0) { c1 += (t1 - c1) * .06f; c2 += (t2 - c2) * .05f; f1.set(c1, 5, b.sr); f2.set(c2, 4, b.sr); }
        gt *= gdec; env += (gt * grain - env) * gatt;
        float x = r.n(), y = f1.bp(x) * 1.5f + f2.bp(x) * .8f + body.lp(x) * .5f;
        float fade = std::min(1.f, (stop - i) / (.02f * b.sr));
        b.d[i] += sat(y * env * 2.2f) * gain * e * fade; e *= dcy;
    }
}

void droplets(Buf& b, float t, float dur, int count, float gain, Rand& r) {
    for (int k = 0; k < count; k++) {
        float at = t + dur * std::pow(r.u(), 1.4f), g = gain * r.expRange(.15f, 1.f), f = r.expRange(700, 3800);
        hiss(b, at, .02f, BP, r.expRange(1800, 6000), 1500, 1.2f, .0003f, .0035f, g, r);
        bubble(b, at + r.range(.002f, .012f), f, r.range(10, 70), r.range(.012f, .045f), g * .45f);
        if (r.chance(.25f)) thump(b, at, 260, 130, .008f, .05f, g * .5f);
    }
}

static void metal(Buf& b, float t, float t60, float bright, float gain, const float* ratio, int n, float f0, Rand& r) {
    Mode m[32]; int c = 0;
    for (int k = 0; k < n && c + 1 < 32; k++) {
        float f = f0 * ratio[k] * (1 + r.range(-.012f, .012f)), a = std::pow(bright, (float)k) * r.range(.6f, 1.f);
        float d = t60 / (1.f + std::pow(f / 5200.f, 1.3f) * 2.2f);
        float split = r.range(.6f, 4.5f);                   // near-degenerate pair: slow beating shimmer
        m[c++] = {f, a, d}; m[c++] = {f + split, a * r.range(.3f, .8f), d * r.range(.7f, 1.f)};
    }
    ring(b, t, m, c, gain, r);
}
void bar(Buf& b, float t, float f0, float t60, float bright, float gain, int n, Rand& r) {
    static const float R[] = {1, 2.756f, 5.404f, 8.933f, 13.344f, 18.638f, 24.81f, 31.86f};
    metal(b, t, t60, bright, gain, R, std::min(n, 8), f0, r);
}
void plate(Buf& b, float t, float f0, float t60, float bright, float gain, int n, Rand& r) {
    static const float R[] = {1, 1.52f, 2.09f, 2.61f, 3.48f, 4.19f, 5.03f, 6.27f, 7.36f, 8.81f, 10.4f, 12.3f, 14.9f, 17.6f};
    metal(b, t, t60, bright, gain, R, std::min(n, 14), f0, r);
}

static float hermite(const std::vector<float>& d, double p) {
    int i = (int)p; float f = (float)(p - i); int n = (int)d.size();
    auto g = [&](int k) { return k >= 0 && k < n ? d[k] : 0.f; };
    float a = g(i - 1), b = g(i), c = g(i + 1), e = g(i + 2);
    float c1 = .5f * (c - a), c2 = a - 2.5f * b + 2 * c - .5f * e, c3 = .5f * (e - a) + 1.5f * (b - c);
    return ((c3 * f + c2) * f + c1) * f + b;
}
void mixIn(Buf& dst, const Buf& src, float t, float gain, float rate) {
    double st = src.sr / dst.sr * rate, p = 0;
    for (int i = dst.at(t); i < dst.n() && p < src.n(); i++, p += st) dst.d[i] += hermite(src.d, p) * gain;
}
void mixWrap(Buf& dst, const Buf& src, float t, float gain, float rate) {
    double st = src.sr / dst.sr * rate, p = 0; int n = dst.n();
    for (int i = dst.at(t) % n; p < src.n(); p += st) { dst.d[i] += hermite(src.d, p) * gain; if (++i == n) i = 0; }
}
void waveshape(Buf& b, float drive) { float inv = 1.f / sat(drive); for (float& x : b.d) x = sat(x * drive) * inv; }
void filter(Buf& b, Band band, float hz, float q, bool loop) {
    Svf f; f.set(hz, q, b.sr); if (loop) for (float x : b.d) f.lp(x);
    for (float& x : b.d) x = band == LP ? f.lp(x) : band == BP ? f.bp(x) : f.hp(x);
}
void room(Buf& b, float size, float wet) {
    static const float T[] = {.0113f, .0197f, .0271f, .0389f, .0533f, .0719f};
    std::vector<float> src = b.d; OnePole lp; lp.set(4200, b.sr);
    for (float& x : src) x = lp.lp(x);
    float g = wet;
    for (float t : T) { int o = (int)(t * size * b.sr); g *= -.8f; for (int i = o; i < b.n(); i++) b.d[i] += src[i - o] * g; }
}

float loudness(const Buf& b) {
    // BS.1770 pre-filter: +4 dB shelf above 1.7 kHz and a 38 Hz high-pass.
    float w = TAU * 1681.97f / b.sr, A = std::pow(10.f, 3.99984f / 40), al = std::sin(w) / (2 * .7072f), c = std::cos(w), q = 2 * std::sqrt(A) * al;
    float a0 = (A + 1) - (A - 1) * c + q;
    float b0 = A * ((A + 1) + (A - 1) * c + q) / a0, b1 = -2 * A * ((A - 1) + (A + 1) * c) / a0, b2 = A * ((A + 1) + (A - 1) * c - q) / a0;
    float a1 = 2 * ((A - 1) - (A + 1) * c) / a0, a2 = ((A + 1) - (A - 1) * c - q) / a0, z1 = 0, z2 = 0;
    Svf hp; hp.set(38.135f, .5f, b.sr);
    int hop = std::max(1, (int)(b.sr * .025f)); double acc[4] = {}, best = 0, cur = 0; int c4 = 0, k = 0;
    for (int i = 0; i < b.n() + hop * 3; i++) {
        float x = i < b.n() ? b.d[i] : 0.f, y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y;
        y = hp.hp(y); cur += (double)y * y;
        if (++k == hop) { k = 0; acc[c4++ & 3] = cur; cur = 0; best = std::max(best, acc[0] + acc[1] + acc[2] + acc[3]); }
    }
    return -.691f + 10.f * std::log10((float)(best / (hop * 4)) + 1e-12f);
}

void finish(Buf& b, float loud, bool loop) {
    Svf dc; dc.set(24, .707f, b.sr);
    if (loop) for (float x : b.d) dc.hp(x);               // settle the filter so that the seam stays continuous
    for (float& x : b.d) x = dc.hp(x);
    float peak = 1e-9f; for (float x : b.d) peak = std::max(peak, std::fabs(x));
    if (!loop) {
        int e = b.n(); while (e > 64 && std::fabs(b.d[e - 1]) < peak * .0006f) e--;
        b.d.resize(e);
        int f = std::min(e / 3, (int)(b.sr * .025f)); for (int i = 0; i < f; i++) b.d[e - 1 - i] *= (float)i / f;
        for (int i = 0; i < std::min(e, 24); i++) b.d[i] *= i / 24.f;
    }
    // Two rounds: the soft ceiling eats some loudness from spiky sounds.
    for (int k = 0; k < 2; k++) {
        float g = std::min(dbToGain(loud - loudness(b)), 2.2f / peak);
        peak = 1e-9f;
        for (float& x : b.d) { x *= g; float a = std::fabs(x); if (a > .6f) x = (x < 0 ? -1.f : 1.f) * (.6f + .36f * std::tanh((a - .6f) / .36f)); peak = std::max(peak, std::fabs(x)); }
    }
}

// ---- voice -------------------------------------------------------------------
float keyed(const std::vector<Key>& k, float t) {
    if (k.empty()) return 1;
    if (t <= k.front().t) return k.front().v;
    for (size_t i = 1; i < k.size(); i++) if (t < k[i].t) {
        float u = (t - k[i - 1].t) / std::max(1e-5f, k[i].t - k[i - 1].t); u = u * u * (3 - 2 * u);
        return mixf(k[i - 1].v, k[i].v, u);
    }
    return k.back().v;
}
static const float* vowel(char c) {
    static const float V[8][5] = {{760, 1180, 2500, 3400, 4300}, {660, 1700, 2450, 3450, 4300}, {500, 1800, 2500, 3400, 4300}, {290, 2250, 2950, 3500, 4400},
                                  {520, 880, 2400, 3300, 4200}, {330, 760, 2250, 3300, 4200}, {620, 1200, 2400, 3300, 4200}, {270, 1050, 2150, 3100, 4000}};
    switch (c) { case 'a': return V[0]; case 'A': return V[1]; case 'e': return V[2]; case 'i': return V[3]; case 'o': return V[4]; case 'u': return V[5]; case 'w': return V[6]; default: return V[7]; }
}
Buf speak(const Utter& u, Rand& r, float sr) {
    Buf b(u.dur + .06f, sr);
    struct Res { float A = 0, B = 0, C = 0, y1 = 0, y2 = 0; float t(float x) { float y = A * x + B * y1 + C * y2; y2 = y1; y1 = y; return y; } } F[5];
    OnePole tilt; Svf asp; asp.set(1900, .6f, sr);
    tilt.set(900 + 5200 * u.effort * u.effort, sr);
    float rasp = 0, raspHz = 75, ph = 0, jit = 1, shim = 1, growl = 0, alt = 1, wob = r.range(0, 6), bub = 1, bubT = 1, wander = 0;
    int nextBub = 0; int N = (int)(u.dur * sr);
    for (int i = 0; i < b.n(); i++) {
        float t = std::min(1.f, (float)i / N);
        if ((i & 31) == 0) {
            size_t k = 0; while (k + 1 < u.vowels.size() && u.vowels[k + 1].first <= t) k++;
            const float* A = vowel(u.vowels.empty() ? 'a' : u.vowels[k].second); const float* Bv = A; float m = 0;
            if (k + 1 < u.vowels.size()) { Bv = vowel(u.vowels[k + 1].second); m = (t - u.vowels[k].first) / std::max(1e-4f, u.vowels[k + 1].first - u.vowels[k].first); m = m * m * (3 - 2 * m); }
            for (int f = 0; f < 5; f++) {
                float hz = mixf(A[f], Bv[f], m) / u.tract; if (f == 0) hz *= 1 + .22f * u.effort;
                hz = std::min(hz * (1 + .01f * std::sin(wob + i * .0007f * (f + 1))), sr * .46f);
                float bw = (f == 0 ? 90.f + 120 * u.effort * u.effort : f == 1 ? 110.f : 170.f + 60 * f) * (1 + .5f * u.breath + .4f * u.gurgle);
                F[f].C = -std::exp(-TAU * bw / sr); F[f].B = 2 * std::exp(-TAU * .5f * bw / sr) * std::cos(TAU * hz / sr); F[f].A = 1 - F[f].B - F[f].C;
            }
            wander += (r.n() - wander) * .05f;
        }
        float f0 = keyed(u.f0, t) * (1 + .03f * wander + .012f * std::sin(wob + i * TAU * 5.6f / sr));
        ph += f0 * jit / sr;
        if (ph >= 1) {
            ph -= 1; jit = 1 + (.008f + .05f * u.rough) * r.n(); shim = 1 + (.05f + .25f * u.rough) * r.n();
            alt = alt > .99f ? 1 - .75f * u.rough : 1;       // period doubling: the rasp of a real scream
            growl = u.rough * r.range(0, .5f);
        }
        const float oq = .62f - .2f * u.effort;
        float g = 0, open = 0;
        if (ph < oq) { float p = ph / oq; g = (2 * p - 3 * p * p) * 1.6f; open = p * (1 - p) * 4; }
        float n = r.n(), src = tilt.lp(g * shim * alt * (1 - growl)) + n * (u.breath * (.12f + .5f * open) + u.rough * .28f * open * u.effort);
        src += asp.bp(n) * u.breath * .25f;
        if (u.gurgle > 0) {
            if (i >= nextBub) { bubT = r.chance(.55f) ? r.range(0, .25f) : r.range(.7f, 1.3f); nextBub = i + (int)(sr * r.expRange(.008f, .05f)); }
            bub += (bubT - bub) * .012f; src *= mixf(1, bub, u.gurgle);
        }
        rasp += raspHz / sr; if (rasp >= 1) { rasp -= 1; raspHz = r.range(52, 105); }      // 50-100 Hz flutter is what makes a scream alarming
        float y = src; for (auto& f : F) y = f.t(y);
        float a = i < N ? keyed(u.amp, t) : 0.f; a *= std::min(1.f, i / (.006f * sr)) * clampf((b.n() - i) / (.06f * sr), 0, 1);
        if (i >= N) a = keyed(u.amp, 1) * clampf((float)(b.n() - i) / (b.n() - N), 0, 1);
        b.d[i] = sat(y * (.7f + 2.2f * u.effort)) * a * (1 - .8f * u.rough * u.effort * (.5f + .5f * std::sin(TAU * rasp)));
    }
    if (u.gurgle > 0) for (int k = 0, c = (int)(u.dur * 34 * u.gurgle); k < c; k++) {
        float at = u.dur * r.u(); bubble(b, at, r.expRange(180, 900), r.range(8, 40), r.range(.02f, .07f), .32f * u.gurgle * keyed(u.amp, at / u.dur));
    }
    return b;
}
}  // namespace snd
