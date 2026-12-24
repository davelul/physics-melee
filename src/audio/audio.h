#pragma once
// All sound is synthesised in code at start-up; there are no asset files.
#include "core/state.h"
class Audio {
public:
    Audio(); ~Audio();
    // ears = camera positions. forwards = camera directions; without them the yaw of the player at each ear is used.
    void update(const GameState& st, const std::vector<Vector3>& ears, float dt);
    void update(const GameState& st, const std::vector<Vector3>& ears, const std::vector<Vector3>& forwards, float dt);
#ifdef __EMSCRIPTEN__
    void idle();              // every frame without a game: volumes still have to reach the mixer
#endif
    void ui(int kind);        // 0 hover, 1 click, 2 deny, 3 buy, 4 start
    // 0 menu, 1 calm, 2 fight, 3 boss, 4 death. Optional: update() picks the mood from RunState by itself, and the
    // menu theme plays whenever update() is not being called. A call here wins for half a second.
    void setMusic(int mood);
    float master = 0.8f, music = 0.6f, sfx = 1.0f;     // may be changed at any time
    struct Impl; std::unique_ptr<Impl> im;
};
