#pragma once
// All sound is synthesised in code at start-up; there are no asset files.
#include "core/state.h"
class Audio {
public:
    Audio(); ~Audio();
    void update(const GameState& st, const std::vector<Vector3>& ears, float dt);  // ears = camera positions
    void ui(int kind);        // 0 hover, 1 click, 2 deny, 3 buy, 4 start
    void setMusic(int mood);  // 0 menu, 1 calm, 2 fight, 3 boss, 4 death
    float master = 0.8f, music = 0.6f, sfx = 1.0f;
    struct Impl; std::unique_ptr<Impl> im;
};
