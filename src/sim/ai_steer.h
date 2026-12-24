#pragma once
// Local avoidance shared by enemies and the player bot.
#include <array>
#include "sim/world.h"

struct Obstacle { Vector3 pos; float r; bool hazard; };
struct SteerWorld {
    std::vector<Obstacle> obs;   // statics first, then props
    size_t fixed = 0;
    float radius = 14;
    const ArenaDef* arena = nullptr;
    void setArena(const ArenaDef* a);
    void refresh(const GameState& st);   // moves the prop entries
    bool nearHazard(Vector3 p, float margin) const;
};
// Turns a wanted direction (length 0..1 = speed) into one that does not end in a wall, a pit or a saw blade.
// sim may be null (then only the known obstacles count).
Vector3 steer(const SteerWorld& sw, const SimWorld* sim, Vector3 pos, Vector3 want, Vector3 last, float bodyR);
