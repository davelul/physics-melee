#pragma once
// Every one-shot and loop in the game, rendered from formulas into 16-bit mono samples at start-up.
#include <atomic>
#include <memory>
#include "audio/synth.h"

namespace snd {
// name, variations, loudness (dB, loudest 100 ms), max simultaneous, priority 0..9, distance at full volume (m), reverb send
#define SND_LIST(X) \
    X(UI_HOVER, 3, -36, 2, 9, 0, 0)            X(UI_CLICK, 3, -27, 3, 9, 0, .05f)         X(UI_DENY, 2, -25, 2, 9, 0, .05f) \
    X(UI_BUY, 3, -22, 2, 9, 0, .1f)            X(UI_START, 1, -15, 1, 9, 0, .4f) \
    X(WHOOSH_DAGGER, 6, -28, 4, 3, 4, .05f)    X(WHOOSH_SWORD, 8, -24, 5, 3, 4, .08f)     X(WHOOSH_GREAT, 6, -20, 4, 4, 5, .12f) \
    X(WHOOSH_BLUNT, 6, -21, 4, 4, 5, .1f)      X(WHOOSH_CHAIN, 4, -22, 2, 4, 5, .1f) \
    X(SLICE_LIGHT, 8, -20, 4, 5, 5, .06f)      X(SLICE_DEEP, 8, -16.5f, 4, 6, 5, .1f)     X(STAB, 6, -18, 3, 6, 5, .07f) \
    X(BONE_CHOP, 8, -15, 3, 6, 6, .12f)        X(BONE_BREAK, 6, -14, 3, 7, 6, .14f)       X(BLUNT, 6, -16, 4, 5, 5, .1f) \
    X(SKULL, 5, -12.5f, 2, 8, 7, .15f)         X(DISMEMBER, 7, -11.5f, 3, 8, 8, .18f)     X(BISECT, 4, -10, 2, 9, 9, .22f) \
    X(GUTS, 5, -17, 2, 6, 5, .1f)              X(PATTER, 6, -27, 4, 2, 4, .12f)           X(SPURT, 5, -23, 3, 4, 4, .06f) \
    X(LIMB_FLOP, 6, -22, 4, 3, 5, .1f)         X(DECAP, 3, -13, 1, 8, 8, .2f) \
    X(PLATE_HIT, 8, -17, 4, 5, 6, .22f)        X(MAIL_HIT, 6, -19, 3, 5, 5, .15f)         X(LEATHER_HIT, 6, -19, 3, 4, 5, .08f) \
    X(ARMOR_DENT, 6, -14, 3, 6, 6, .22f)       X(ARMOR_BREAK, 4, -11.5f, 2, 8, 8, .28f) \
    X(CLASH_LIGHT, 8, -18, 4, 5, 6, .25f)      X(CLASH_HEAVY, 8, -13, 3, 7, 8, .3f)       X(CLASH_WOOD, 5, -17, 3, 5, 6, .15f) \
    X(SCRAPE, 4, -22, 2, 3, 5, .2f)            X(BLOCK_WOOD, 6, -14.5f, 3, 6, 7, .2f)     X(BLOCK_METAL, 6, -14, 3, 6, 7, .28f) \
    X(HIT_STONE, 6, -19, 3, 4, 6, .25f)        X(HIT_WOOD, 5, -18, 3, 4, 6, .15f)         X(WEAPON_DROP, 5, -19, 3, 3, 5, .25f) \
    X(WEAPON_BREAK, 4, -12, 2, 8, 8, .28f) \
    X(STEP_LIGHT, 8, -33, 6, 1, 4, .1f)        X(STEP_HEAVY, 6, -25, 4, 2, 6, .15f)       X(STEP_ARMOR, 6, -29, 4, 1, 4, .15f) \
    X(JUMP, 4, -29, 2, 2, 4, .05f)             X(LAND, 5, -22, 3, 3, 5, .12f)             X(BODYFALL, 6, -18, 4, 4, 6, .15f) \
    X(BODYFALL_ARMOR, 4, -15.5f, 3, 5, 7, .22f) X(KICK, 4, -16, 2, 5, 5, .1f) \
    X(BOW_CREAK, 4, -26, 2, 3, 3, .03f)        X(BOW_RELEASE, 5, -18, 4, 5, 6, .12f)      X(CROSSBOW, 4, -15, 3, 5, 7, .18f) \
    X(ARROW_FLY, 2, -25, 5, 3, 3, .05f)        X(ARROW_FLESH, 5, -17, 3, 6, 6, .1f)       X(ARROW_HARD, 5, -19, 3, 4, 6, .2f) \
    X(FIRE_LOOP, 1, -25, 3, 3, 4, .05f)        X(IGNITE, 3, -17, 2, 5, 6, .15f)           X(EXPLOSION, 3, -8, 2, 9, 14, .35f) \
    X(GOLD, 5, -23, 3, 6, 5, .1f)              X(PICKUP, 3, -23, 2, 6, 5, .08f)           X(REVIVE, 1, -17, 1, 8, 8, .35f) \
    X(HEARTBEAT, 3, -17, 1, 9, 0, 0)           X(SLOWMO, 2, -17, 1, 8, 0, .1f) \
    X(GRUNT, 8, -24, 3, 4, 5, .1f)             X(PAIN, 8, -18, 4, 6, 7, .18f)             X(SCREAM, 7, -15.5f, 2, 8, 8, .28f) \
    X(DEATH, 7, -17, 3, 7, 7, .2f)             X(GURGLE, 5, -20, 3, 7, 5, .12f)           X(WARCRY, 7, -16, 3, 5, 9, .28f) \
    X(CACKLE, 4, -18, 2, 5, 8, .25f)           X(ROAR, 5, -9.5f, 2, 9, 14, .4f) \
    X(CROWD_LOOP, 1, -30, 2, 9, 0, 0)          X(CHEER, 4, -20, 3, 7, 0, .1f)             X(GASP, 3, -22, 2, 7, 0, .1f) \
    X(BOO, 2, -23, 1, 6, 0, .1f) \
    X(HORN, 2, -13, 1, 9, 0, .45f)             X(WAVE_CLEAR, 1, -14, 1, 9, 0, .4f)        X(BOSS_HIT, 1, -9.5f, 1, 9, 0, .5f) \
    X(PLAYER_DOWN, 1, -13, 1, 9, 0, .4f)       X(GAME_OVER, 1, -13, 1, 9, 0, .5f)         X(VICTORY, 1, -13, 1, 9, 0, .45f) \
    X(DRUM_BIG, 4, -14, 4, 9, 0, .3f)          X(DRUM_DOUM, 4, -18, 4, 9, 0, .12f)        X(DRUM_TEK, 5, -21, 6, 9, 0, .1f) \
    X(DRUM_RATTLE, 4, -27, 6, 9, 0, .08f)      X(DRUM_ANVIL, 3, -22, 3, 9, 0, .3f)        X(DRUM_HUH, 4, -17, 2, 9, 0, .3f) \
    X(BELL, 1, -18, 3, 9, 0, .5f)

enum Sfx : uint8_t {
#define X(name, ...) S_##name,
    SND_LIST(X)
#undef X
    SFX_COUNT, SFX_NONE = 255
};
struct SfxDef { const char* name; int variants; float loud; int maxInst; int prio; float ref; float send; };
extern const SfxDef SFX[SFX_COUNT];

struct Sample {
    std::vector<int16_t> d; float sr = SR; bool loop = false;
    std::atomic<bool> ready{false};
};
constexpr int MAX_VAR = 8;

Buf renderSfx(Sfx id, int variant);        // finished floating point sound, deterministic

struct Bank {
    Sample s[SFX_COUNT][MAX_VAR];
    std::atomic<int> next{0}, done{0}; std::atomic<bool> cancel{false};
    void work();                           // call from any number of threads; returns when nothing is left to render
    bool render(int job);                  // one variation: job = id + SFX_COUNT * variant; false if there is no such
    static int jobs();
    bool complete() const { return done.load() >= jobs(); }
    // A rendered variation (or null while the workers have not come that far).
    const Sample* get(Sfx id, uint32_t rnd) const;
};
}  // namespace snd
