#pragma once
// DSP toolkit for the sound synthesiser. Pure C++: no raylib, no game types, so it can be tested offline.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <vector>

#if (defined(__SSE2__) || defined(_M_X64)) && !defined(__EMSCRIPTEN__)
#include <xmmintrin.h>
#endif

namespace snd {
// Decaying filters drift into denormal numbers, which are ~50x slower; every audio thread flushes them to zero.
inline void flushDenormals() {
#if (defined(__SSE2__) || defined(_M_X64)) && !defined(__EMSCRIPTEN__)
    _mm_setcsr(_mm_getcsr() | 0x8040);
#endif
}
constexpr float TAU = 6.28318530718f;
constexpr int SR = 48000;          // mixing rate

struct Rand {
    uint32_t s;
    explicit Rand(uint32_t seed = 1) : s(seed * 2654435761u ^ 0x9E3779B9u) { if (!s) s = 1; next(); next(); next(); }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float u() { return (float)(next() >> 8) * (1.f / 16777216.f); }
    float n() { return (float)(int32_t)next() * (1.f / 2147483648.f); }
    float range(float a, float b) { return a + (b - a) * u(); }
    float expRange(float a, float b) { return a * std::pow(b / a, u()); }
    float gauss() { return (u() + u() + u() + u() - 2.f) * 1.732f; }
    int i(int k) { return k > 0 ? (int)(next() >> 4) % k : 0; }
    bool chance(float p) { return u() < p; }
};

inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
inline float dbToGain(float db) { return std::pow(10.f, db * .05f); }
inline float midiHz(float m) { return 440.f * std::exp2((m - 69.f) / 12.f); }
// tanh-like, cheap, exact limits at +-3
inline float sat(float x) { x = clampf(x, -3.f, 3.f); return x * (27.f + x * x) / (27.f + 9.f * x * x); }

// Topology-preserving state variable filter.
struct Svf {
    float g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0, s1 = 0, s2 = 0;
    void set(float hz, float q, float sr) {
        g = std::tan(3.14159265f * clampf(hz, 10.f, sr * .47f) / sr); k = 1.f / q;
        a1 = 1.f / (1.f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void tick(float x, float& lp, float& bp) {
        float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; lp = v2; bp = v1;
    }
    float lp(float x) { float l, b; tick(x, l, b); return l; }
    float bp(float x) { float l, b; tick(x, l, b); return b * k; }   // unity gain at the centre
    float hp(float x) { float l, b; tick(x, l, b); return x - k * b - l; }
};
struct OnePole {
    float a = 1, y = 0;
    void set(float hz, float sr) { a = 1.f - std::exp(-TAU * std::min(hz, sr * .49f) / sr); }
    float lp(float x) { y += a * (x - y); return y; }
    float hp(float x) { return x - lp(x); }
};

// Band-limited sawtooth, -1..1.
struct Saw {
    float p = 0;
    float tick(float inc) {
        p += inc; if (p >= 1) p -= 1;
        float v = 2 * p - 1;
        if (p < inc) { float t = p / inc; v -= t + t - t * t - 1; }
        else if (p > 1 - inc) { float t = (p - 1) / inc; v -= t * t + t + t + 1; }
        return v;
    }
};

struct Buf {
    std::vector<float> d; float sr;
    explicit Buf(float sec = 0, float rate = (float)SR) : d((size_t)(sec * rate)), sr(rate) {}
    int n() const { return (int)d.size(); }
    float sec() const { return d.size() / sr; }
    int at(float t) const { return std::max(0, (int)(t * sr)); }
};

struct Mode { float f, a, t60; };                       // Hz, amplitude, seconds to -60 dB
enum Band { LP, BP, HP };

// ---- building blocks; all ADD into the buffer starting at time t ----
void ring(Buf& b, float t, const Mode* m, int n, float gain, Rand& r);
inline void ring(Buf& b, float t, std::initializer_list<Mode> m, float gain, Rand& r) { ring(b, t, m.begin(), (int)m.size(), gain, r); }
// Filtered noise: cutoff glides f0->f1 exponentially, attack/decay in seconds (decay = time constant), ends at dur.
void hiss(Buf& b, float t, float dur, Band band, float f0, float f1, float q, float attack, float decay, float gain, Rand& r);
// Pitch-dropping sine with saturation: the body of every impact.
void thump(Buf& b, float t, float f0, float f1, float drop, float t60, float gain, float drive = 1);
// Rising sine blip of a collapsing gas bubble in liquid.
void bubble(Buf& b, float t, float f, float rise, float t60, float gain);
// Burst of fibre snaps (bone, wood): clicks that each excite a very short resonance.
void snaps(Buf& b, float t, float dur, int count, float fLo, float fHi, float gain, Rand& r);
// Granular wet noise: resonances wander while sticky grains open and close. env: 0 flat, >0 decays.
void squelch(Buf& b, float t, float dur, float fLo, float fHi, float grainsPerSec, float decay, float gain, Rand& r);
// Droplets on stone.
void droplets(Buf& b, float t, float dur, int count, float gain, Rand& r);
// Metal plates/bars: free-bar partials with split pairs and frequency dependent damping.
void bar(Buf& b, float t, float f0, float t60, float bright, float gain, int partials, Rand& r);
void plate(Buf& b, float t, float f0, float t60, float bright, float gain, int partials, Rand& r);
void mixIn(Buf& dst, const Buf& src, float t, float gain, float rate = 1);
void mixWrap(Buf& dst, const Buf& src, float t, float gain, float rate);        // wraps around: seamless loops
void waveshape(Buf& b, float drive);
void filter(Buf& b, Band band, float hz, float q = .707f, bool loop = false);
void room(Buf& b, float size, float wet);               // a few early reflections, baked into big hits

// K-weighted loudness of the loudest 100 ms, dB.
float loudness(const Buf& b);
// Removes DC, trims the silent tail, fades the end and scales to the wanted loudness with a soft peak ceiling.
void finish(Buf& b, float loud, bool loop = false);

// ---- vocal tract ----
struct Key { float t, v; };                              // t 0..1 of the duration
struct Utter {
    float dur = .5f;
    std::vector<Key> f0;                                 // Hz
    std::vector<Key> amp;                                // 0..1
    std::vector<std::pair<float, char>> vowels;          // time 0..1, one of a A e i o u w m
    float effort = .5f;                                  // 0 soft .. 1 scream: brighter source, tighter throat
    float rough = 0;                                     // subharmonics and false-fold growl
    float breath = .1f;
    float gurgle = 0;                                    // blood in the throat
    float tract = 1;                                     // 1 = grown man, 1.25 = giant, .85 = small
};
Buf speak(const Utter& u, Rand& r, float sr = 32000);
float keyed(const std::vector<Key>& k, float t);
}  // namespace snd
