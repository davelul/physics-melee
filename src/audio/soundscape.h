#pragma once
// Listens to GameState and decides what is heard: events to samples, voices per body, space, crowd and score mood.
#include <unordered_map>
#include "audio/mixer.h"
#include "core/state.h"

class Soundscape {
public:
    explicit Soundscape(snd::Mixer& m, uint32_t seed = 1) : mx(m), rng(seed) {}
    // forwards may be shorter than ears; missing ones are guessed from the player closest to that ear.
    void step(const GameState& st, const std::vector<Vector3>& ears, const std::vector<Vector3>& forwards, float dt);
    void ui(int kind);
    void setMusic(int mood);
    int played[snd::SFX_COUNT]{};            // statistics for tests
    float crowdHeat = 0;
private:
    struct Ear { Vector3 pos, fwd, right; uint16_t actor; };
    struct Place { float l, r, lp, send, dist; bool audible; };
    struct Recent { uint8_t id; Vector3 pos; double t; float gain; };
    struct Loose { Vector3 vel; double quiet; bool seen; };
    enum Cd : uint32_t { CD_CUT = 1, CD_DEEP, CD_BONE, CD_STAB, CD_CLASH, CD_SCRAPE, CD_SWING, CD_VOICE, CD_WALL, CD_FIRE, CD_GUTS, CD_ARMOR, CD_BLOCK, CD_STEP, CD_SPLASH, CD_FALL };

    bool ready(Cd what, uint32_t who, float seconds);     // true (and re-armed) when the cooldown has passed
    Place place(Vector3 p, float ref) const;
    void play(snd::Sfx id, Vector3 pos, float gain = 1, float rate = 1, float delay = 0, uint32_t key = 0);
    void flat(snd::Sfx id, float gain = 1, float rate = 1, float delay = 0, float pan = 0);
    void musical(snd::Sfx id, float gain = 1, float delay = 0);          // transposed to the key of the score
    void voice(const Actor& a, snd::Sfx id, float gain = 1, float delay = 0, float pitch = 1);
    void loop(uint32_t key, snd::Sfx id, Vector3 pos, float gain, float rate);
    void event(const GameState& st, const Event& e);
    void impact(const GameState& st, const Event& e, bool block);
    void ambience(const GameState& st, float dt);
    void loosePieces(const GameState& st);
    void mood(const GameState& st, float dt);
    void cheer(float amount, bool gasp = false);
    Vector3 mouth(const GameState& st, const Actor& a) const;

    snd::Mixer& mx; snd::Rand rng;
    std::vector<Ear> ears; Recent recent[32]{}; int nextRecent = 0;
    std::unordered_map<uint64_t, double> cd; std::unordered_map<uint64_t, Loose> loose;
    std::unordered_map<uint16_t, float> bossHp; std::unordered_map<uint16_t, uint32_t> status;
    std::vector<uint32_t> keys, liveKeys;                 // loops that are sounding / were refreshed this frame
    uint8_t last[snd::SFX_COUNT]{};
    double now = 0, cheerAt = -9, beatAt = 0, cryAt = 0, roarAt = 0, slowAt = -9, moodHold = -9; float heat = 0, prevScale = 1; int phase = -1;
    std::vector<Vector3> dismembered;
};
