// Audio of the browser version. The soundscape decides what is heard here on the page's thread; the mixer itself runs in
// an audio worklet (lyd.cpp, lyd.js), so that a slow frame never makes the sound stutter.
#include "audio/audio.h"
#include <emscripten.h>
#include <cstdlib>
#include <cstring>
#include "audio/soundscape.h"
#include "web/lyd.h"

// clang-format off
EM_JS(void, jsLydStart, (uint32_t seed), { Module['RSSide'].sound(seed); })
EM_JS(int, jsLydReady, (int* out, int cap), { return Module['RSSide'].soundReady(out, cap); })
EM_JS(int, jsLydFrame, (const uint8_t* d, int n), { return Module['RSSide'].soundFrame(d, n); })
// clang-format on

struct Audio::Impl {
    snd::Mixer mixer; Soundscape scape; std::vector<uint8_t> out; bool idle = false;
    explicit Impl(uint32_t seed) : mixer(seed), scape(mixer, seed) {}
    void send(const Audio& a) {
        using namespace snd;
        int jobs[64];
        for (int n = jsLydReady(jobs, 64); n-- > 0;) mixer.bank.s[jobs[n] % SFX_COUNT][jobs[n] / SFX_COUNT].ready = true;
        LydFrame f{std::clamp(a.master, 0.f, 1.f), std::clamp(a.music, 0.f, 1.5f), std::clamp(a.sfx, 0.f, 1.5f), mixer.timeScale, mixer.intensity, mixer.takeDuck(), mixer.mood, mixer.holdMood, mixer.runSeed, mixer.beats(), 0};
        out.resize(sizeof f);
        mixer.drain([&](PlayCmd c) {
            intptr_t job = 0;
            if (c.s) { auto k = c.s - &mixer.bank.s[0][0]; job = k / MAX_VAR + SFX_COUNT * (k % MAX_VAR) + 1; }
            c.s = (const Sample*)job;
            out.insert(out.end(), (uint8_t*)&c, (uint8_t*)&c + sizeof c); f.commands++;
        });
        memcpy(out.data(), &f, sizeof f);
        mixer.tonic = jsLydFrame(out.data(), (int)out.size());
    }
};

Audio::Audio() {
    uint32_t seed = (uint32_t)(emscripten_get_now() * 1000) | 1;
    im = std::make_unique<Impl>(seed);
    jsLydStart(seed);
}
Audio::~Audio() = default;
void Audio::update(const GameState& st, const std::vector<Vector3>& ears, float dt) { update(st, ears, {}, dt); }
void Audio::update(const GameState& st, const std::vector<Vector3>& ears, const std::vector<Vector3>& forwards, float dt) { im->scape.step(st, ears, forwards, dt); im->send(*this); }
void Audio::idle() { im->send(*this); }
void Audio::ui(int kind) { im->scape.ui(kind); im->send(*this); }
void Audio::setMusic(int mood) { im->scape.setMusic(mood); im->send(*this); }
