#pragma once
// Client-side cosmetic gore: blood particles, spurting stumps, intestine ropes, organs, drips, decals.
// Driven only by GameState + events, never affects the simulation.
#include "render/renderer.h"
class Gore {
public:
    Gore(); ~Gore();
    void loadArena(uint16_t id, uint32_t seed);
    void update(const GameState& st, float dt);   // consumes st.events (read only), dt already time-scaled
    std::vector<ExtraDraw> extra;                 // rebuilt every update
    std::vector<BloodInstance> drops;
    std::vector<DecalStamp> newDecals;            // only this frame's
    struct Impl; std::unique_ptr<Impl> im;
};
