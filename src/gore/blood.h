#pragma once
// Airborne drops, splats, pools, wall runs, footprints.
#include "gore/ground.h"
#include "render/renderer.h"

enum DropKind : uint8_t { DK_BLOOD, DK_MIST, DK_SPARK, DK_DUST, DK_INK };

struct Blood {
    static constexpr int MAX_DROPS = 6000, MAX_DECALS = 220, MAX_POOLS = 48, MAX_RUNS = 16;
    struct Drop { Vector3 p, v; float size, age, life; DropKind kind; Color c; };
    struct Pool { Vector3 p, n; float vol = 0, r = 0, stamped = 0, age = 0; uint32_t seed = 0; Color c{}; bool on = false; };
    struct Run { Vector3 p, n; float left = 0, speed = 0, size = 0, acc = 0; Color c{}; };

    const Ground* ground = nullptr;
    std::vector<DecalStamp>* out = nullptr;
    Rng rng{77};
    bool ink = false;                       // gore switched off: everything is black ink
    std::vector<Drop> drops;
    Pool pools[MAX_POOLS];
    std::vector<Run> runs;
    size_t recycle = 0;
    float wallTokens = 110;

    void clear();
    void drop(Vector3 p, Vector3 v, float size, DropKind k = DK_BLOOD, float pre = 0);   // pre: seconds already in flight
    // n drops in a cone around v; jitter in m/s
    void burst(Vector3 p, Vector3 v, float jitter, int n, float sizeLo, float sizeHi, float posJitter = .01f);
    float load() const { return (float)drops.size() / MAX_DROPS; }
    int scaled(float n) const { return (int)(n * std::clamp(1.25f - load() * 1.2f, .08f, 1.f)); }

    void stamp(Vector3 p, Vector3 n, Vector3 along, float elong, float size, Color c, bool important = false);
    void feedPool(Vector3 p, Vector3 n, float litres);
    float wetAt(Vector3 p) const;
    void addWet(Vector3 p, float area);
    void update(float dt);
    Color colour(float fresh = 1);          // 1 = arterial, 0 = dark venous
private:
    static constexpr int G = 256; static constexpr float CELL = .25f;
    std::vector<float> wet;                 // litre-ish film per cell, world centred
};
