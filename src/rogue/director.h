#pragma once
#include "sim/world.h"
// Owns the roguelike run: lobby -> waves -> rewards/shop -> bosses -> next act. Writes st.run and spawns actors.
class Director {
public:
    explicit Director(uint32_t seed);
    ~Director();
    void playerJoin(SimWorld& w, int slot, const char* name);
    void playerLeave(SimWorld& w, int slot);
    void meta(SimWorld& w, int slot, const MetaCommand& c);
    void step(SimWorld& w, float dt);          // called every tick before SimWorld::step
    struct Impl;
    std::unique_ptr<Impl> im;
};
