#pragma once
// Generative medieval score. Runs on the audio thread: no allocation, no locks, everything seeded.
#include "audio/bank.h"

namespace snd {
enum Mood { MU_MENU, MU_CALM, MU_FIGHT, MU_BOSS, MU_DEATH, MU_COUNT };

class Score {
public:
    static constexpr int BLOCK = 32;
    void init(const Bank* bank, uint32_t seed);
    void reseed(uint32_t seed);                       // new run: new key, theme, tempi and patterns from the next bar on
    void set(int mood, float intensity) { wantMood = mood; wantIntensity = clampf(intensity, 0, 1); }
    void block(float* L, float* R, float* send);      // overwrites BLOCK frames
    int tonic() const { return tonicOff; }            // semitones above D
    int mood() const { return cur; }
    int bar() const { return barNo; }

    enum Inst : uint8_t { I_LEAD, I_LEAD2, I_BASS, I_FLUTE, I_PLUCK, I_CHOIR, I_DRUM, I_BUZZ, I_CHOIR_OFF };
    struct Note { int64_t t; float dur; float pitch; float vel; Inst inst; uint8_t art; };       // pitch: MIDI, or Sfx id for drums; art: 1 legato, 2 grace
    void (*trace)(void*, const Note&) = nullptr; void* traceCtx = nullptr;                        // test hook: piano roll
    int layers = 255;                                 // bit per layer: lead, second, bass, flute, lyre, choir, drums, drone

private:
    struct Meter { int steps, groups; int group[4]; int perBeat; };                                // group: steps in each beat group
    struct Mel { int8_t step, dur, deg; };                                                         // deg: scale degree relative to the tonic
    struct Phrase { Mel n[72]; int count = 0; };
    static constexpr int MAXV = 80;

    void nextBar();
    void startMood(int m); void rollRun(); void moodChange(int64_t t);
    void composeSection();
    void phrase(Phrase& out, uint32_t rhythm, int from, int reg, int bar0, bool cadence);
    static int nearestChord(int deg, int root);
    float degPitch(int deg) const;
    void push(int64_t t, Inst i, float pitch, float vel, float dur, uint8_t art = 0);
    void at(float step, Inst i, float pitch, float vel, float durSteps, float loose = 1, uint8_t art = 0);
    void drum(float step, Sfx s, float vel, float loose = 1);
    void drums(); void melody(); void harmony(); void fill(int len, float vel);
    void fire(const Note& n);

    const Bank* bank = nullptr;
    Rand rng{1}; uint32_t runSeed = 1;
    int64_t now = 0, barAt = 0; double stepLen = 6000;
    int cur = -1, wantMood = MU_MENU; float wantIntensity = 0, inten = 0;
    int tonicOff = 0, barNo = 0, section = 0; bool pendingSeed = false;
    int contour[16]{}; int8_t scale[7]{}; Meter meter{}; int prog[8]{}; int drumPat = 0, bassPat = 0, pluckPat = 0, leadKind = 0; bool breakdown = false;
    Phrase A, A2, B; int choirV[3]{};
    Note q[MAXV * 4]; int qn = 0;

    // ---- instruments ----
    struct Bowed { Saw a, b; float hz = 200, to = 200, glide = .001f, env = 0, tgt = 0, vel = 0, vib = 0, vph = 0, cut = 0; int64_t off = 0; int age = 0; Svf lp; OnePole bow; float att = .001f, rel = .001f; };
    Bowed bow[4];                                      // lead, second, bass L, bass R
    struct Flute { float hz = 400, to = 400, ph = 0, env = 0, tgt = 0, vel = 0, vph = 0, chiff = 0; int64_t off = 0; int age = 0; Svf breath; } flute;
    struct Pluck { float d[1200]; int len = 0, p = 0; float frac = 0, y = 0, damp = .5f, loss = .996f, e = 0, pan = 0, xm = 0, ym = 0; } pluck[8]; int nextPluck = 0; float tmp[1200]{};
    struct Choir { Saw s[3]; float hz = 100, to = 100, drift[3]{}; } choir[3]; float chEnv = 0, chTgt = 0, vowel = 0, chVel = 0; Svf form[2][4]; int64_t chOff = 0;
    struct Hit { const Sample* s = nullptr; double p = 0; float rate = 1, l = 0, r = 0, snd = 0; } hit[20]; int nextHit = 0;
    Saw drone[5]; float buzz = 0, buzzTgt = 0, wheel = 0; Svf droneBody[3], buzzBp; OnePole droneLp;
    Svf leadBody[4], bassBody[3];
    Rand nz{77};
    float gain[8]{}, gainTgt[8]{};                      // smoothed layer levels by Inst, [7] = drone
};
}  // namespace snd
