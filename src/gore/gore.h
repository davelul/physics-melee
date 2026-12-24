#pragma once
// Client-side cosmetic gore: blood particles, spurting stumps, intestine ropes, organs, drips, decals.
// Driven only by GameState + events, never affects the simulation.
//
// Conventions for the renderer:
//   BloodInstance.size / DecalStamp.size are radii in metres.
//   DecalStamp.dir is tangent to the surface; its LENGTH (1..6) is how much longer than wide the splat is.
//   ExtraDraw.key always has bit 62 set, so it cannot collide with keys made from piece/weapon ids. rev changes when the
//   mesh behind the key changed; intestines and wobbling organs do that every frame while they move.
//   ExtraDraw.mesh stays valid until the next update()/loadArena().
#include "render/renderer.h"
class Gore {
public:
    Gore(); ~Gore();
    void loadArena(uint16_t id, uint32_t seed);
    void update(const GameState& st, float dt);   // consumes st.events (read only), dt already time-scaled
    bool enabled = true;                          // false: no organs, no blood, only splashes of black ink
    std::vector<ExtraDraw> extra;                 // rebuilt every update
    std::vector<BloodInstance> drops;
    std::vector<DecalStamp> newDecals;            // only this frame's
    struct Impl; std::unique_ptr<Impl> im;
};
