#pragma once
// What the game sends to the sound module each frame. Both sides are wasm32 built from the same source.
#include "audio/mixer.h"

struct LydFrame {
    float master, music, sfx, timeScale, intensity, duck;
    int mood, holdMood; uint32_t runSeed, beats; int commands;      // then `commands` PlayCmd; their sample pointer is a job number + 1
};
