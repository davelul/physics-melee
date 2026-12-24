#pragma once
// Real-time mixer: 48 voices, one arena reverb, the score, slow motion, ducking and a look-ahead limiter.
// The game thread talks to it through a lock-free queue and a few atomics; render() never allocates or locks.
#include "audio/bank.h"
#include "audio/music.h"

namespace snd {
struct PlayCmd {
    enum Type : uint8_t { PLAY, STOP } type = PLAY;
    uint8_t id = 0, prio = 0; bool timeless = false;     // timeless: not affected by slow motion (interface)
    uint32_t key = 0;                                     // != 0: a second PLAY with the same key moves the running voice
    const Sample* s = nullptr;
    float l = 1, r = 1, send = 0, lp = 20000, rate = 1, delay = 0, start = 0;    // delay in seconds, start 0..1 of the sample
};

class Mixer {
public:
    static constexpr int VOICES = 48, SLOTS = 60, B = Score::BLOCK;
    explicit Mixer(uint32_t seed);
    // ---- game thread ----
    bool push(const PlayCmd& c);                          // false if the queue is full (the sound is dropped)
    void duck(float amount) { float o = duckReq.load(); while (amount > o && !duckReq.compare_exchange_weak(o, amount)) {} }
    void heartbeat() { beat.fetch_add(1, std::memory_order_relaxed); }     // without it for a second the mixer falls back to the menu
    Bank bank;
    std::atomic<float> master{.8f}, musicVol{.6f}, sfxVol{1}, timeScale{1}, intensity{0};
    std::atomic<int> mood{MU_MENU}, tonic{0}, active{0};
    std::atomic<bool> holdMood{false};                    // keep `mood` even without heartbeats
    std::atomic<uint32_t> runSeed;
    // ---- audio thread ----
    void render(float* interleaved, int frames);
    // Browser version: the game thread has a mixer that never renders. It hands everything over to the one in the
    // audio worklet, once a frame.
    template <class F> void drain(F f) { uint32_t t = tail.load(), h = head.load(); while (t != h) f(ring[t++ & 1023]); tail.store(t); }
    float takeDuck() { return duckReq.exchange(0); }
    uint32_t beats() const { return beat.load(); }
    Score score;
private:
    struct Voice { const Sample* s = nullptr; double p = 0; float rate = 1, l = 0, r = 0, tl = 0, tr = 0, send = 0, a = 1, y1 = 0, y2 = 0; uint32_t key = 0, age = 0; int delay = 0; uint8_t id = 0, prio = 0; bool timeless = false, dying = false; } v[SLOTS];
    void chunk();
    void command(const PlayCmd& c);
    void reverb(const float* in, float* L, float* R);
    PlayCmd ring[1024]; std::atomic<uint32_t> head{0}, tail{0};
    std::atomic<float> duckReq{0}; std::atomic<uint32_t> beat{0};
    float out[B * 2]{}, pend[B * 2]{}; int outPos = B; float limG = 1, needPrev = 1;
    float slow = 1, duckEnv = 0, duckHold = 0, gm = 0, gs = 1; Svf lpL, lpR;
    float mus[3][B * 2 + 4]{}; double musPos = 0; int musN = 0;
    uint32_t lastBeat = 0; int silent = 1 << 20;
    float fdn[8][3072]{}, pre[2048]{}, damp[8]{}; int fp = 0; OnePole revHp;
};
}  // namespace snd
