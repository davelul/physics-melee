// The sound module of the browser version (lyd.wasm): synthesiser and mixer without the game. The same file runs twice,
// in a worker that renders the samples (job) and in the audio worklet that mixes (everything else). See lyd.js.
#include <emscripten/emscripten.h>
#include <cstring>
#include "web/lyd.h"
using namespace snd;

static Mixer* mixer;
static std::vector<int16_t> done;
static std::vector<uint8_t> inbox;
static float mix[128 * 2], planar[128 * 2];
static uint32_t lastBeat = 0;
static float rate; static bool loop;
static Sample* sample(int job) { return &mixer->bank.s[job % SFX_COUNT][job / SFX_COUNT]; }

extern "C" {
EMSCRIPTEN_KEEPALIVE int lyd_jobs() { return SFX_COUNT * MAX_VAR; }
// ---- worker: renders one sample, returns its length (0 = no such variation)
EMSCRIPTEN_KEEPALIVE int lyd_job(int job) {
    static Bank* bank = new Bank;
    if (!bank->render(job)) return 0;
    Sample& s = bank->s[job % SFX_COUNT][job / SFX_COUNT];
    done = std::move(s.d); s.d = {}; rate = s.sr; loop = s.loop;
    return (int)done.size();
}
EMSCRIPTEN_KEEPALIVE int16_t* lyd_job_data() { return done.data(); }
EMSCRIPTEN_KEEPALIVE float lyd_job_rate() { return rate; }
EMSCRIPTEN_KEEPALIVE int lyd_job_loop() { return loop; }
// ---- worklet
EMSCRIPTEN_KEEPALIVE void lyd_init(uint32_t seed) { mixer = new Mixer(seed); }
EMSCRIPTEN_KEEPALIVE int16_t* lyd_sample(int job, int n) { sample(job)->d.resize((size_t)n); return sample(job)->d.data(); }
EMSCRIPTEN_KEEPALIVE void lyd_ready(int job, float rate, int loop) { Sample& s = *sample(job); s.sr = rate; s.loop = loop; s.ready = true; }
EMSCRIPTEN_KEEPALIVE uint8_t* lyd_inbox(int n) { inbox.resize((size_t)n); return inbox.data(); }
EMSCRIPTEN_KEEPALIVE int lyd_frame() {                 // returns the key the score is in
    LydFrame f; if (inbox.size() < sizeof f) return 0;
    memcpy(&f, inbox.data(), sizeof f);
    Mixer& m = *mixer;
    m.master = f.master; m.musicVol = f.music; m.sfxVol = f.sfx; m.timeScale = f.timeScale; m.intensity = f.intensity; m.mood = f.mood; m.holdMood = f.holdMood; m.runSeed = f.runSeed;
    if (f.duck > 0) m.duck(f.duck);
    if (f.beats != lastBeat) { lastBeat = f.beats; m.heartbeat(); }
    for (int k = 0; k < f.commands && sizeof f + (size_t)(k + 1) * sizeof(PlayCmd) <= inbox.size(); k++) {
        PlayCmd c; memcpy(&c, inbox.data() + sizeof f + (size_t)k * sizeof c, sizeof c);
        int job = (int)(intptr_t)c.s - 1; c.s = nullptr;
        if (c.type == PlayCmd::PLAY) { if (job < 0 || job >= lyd_jobs() || !sample(job)->ready) continue; c.s = sample(job); }
        m.push(c);
    }
    return m.tonic;
}
EMSCRIPTEN_KEEPALIVE float* lyd_render() {             // 128 frames, left then right
    mixer->render(mix, 128);
    for (int k = 0; k < 128; k++) { planar[k] = mix[k * 2]; planar[k + 128] = mix[k * 2 + 1]; }
    return planar;
}
}
