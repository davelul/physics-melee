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

// Walking map of the arena: floor heights, walls, lava and traps on a grid, with one distance field per target.
class NavGrid {
public:
    void bake(const SimWorld& w, float radius);          // once per arena
    void updateProps(const SteerWorld& sw);              // traps and heavy props move now and then
    void aim(uint16_t target, Vector3 pos);              // rebuilds the field that leads to this actor
    // Direction to walk from `from` toward the target at `to`: straight when the way is open.
    Vector3 lead(uint16_t target, Vector3 from, Vector3 to) const;
    bool ready() const { return n > 0; }
private:
    static constexpr float CELL = .5f;
    int n = 0; float org = 0;
    std::vector<float> height;           // 99 = wall or nothing to stand on
    std::vector<uint8_t> extra;          // 0 free .. 255 blocked (props, lava)
    struct Field { uint16_t id; std::vector<float> d; };
    std::vector<Field> fields;
    int at(float v) const { return std::clamp((int)floorf((v - org) / CELL), 0, n - 1); }
    int cell(Vector3 p) const { return at(p.z) * n + at(p.x); }
    bool open(int c) const { return height[c] < 90 && extra[c] < 255; }
    bool clear(Vector3 a, Vector3 b) const;
};
