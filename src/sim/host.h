#pragma once
#include "rogue/director.h"
#include "sim/ai.h"
#include "sim/world.h"
// Everything authoritative, no window needed (also used by tests and the headless bot run).
class Host {
public:
    explicit Host(uint32_t seed);
    void join(int slot, const char* name) { dir.playerJoin(sim, slot, name); }
    void leave(int slot) { dir.playerLeave(sim, slot); }
    void input(int slot, const Intent& in);
    void meta(int slot, const MetaCommand& c) { dir.meta(sim, slot, c); }
    void tick();   // one SIM_DT
    GameState& state() { return sim.st; }
    SimWorld sim;
    Director dir;
    AiPtr ai;
};
