#pragma once
// Intestines (and optic nerves): position-based rope that pays out of a wound, piles up, drags and can be cut.
#include "gore/organ_mesh.h"
#include "gore/blood.h"

struct RopeEnd {            // where one end disappears into a body
    uint32_t piece = 0;     // 0 = loose
    Vector3 local{}, out{}; // part-local exit point and outward direction
    int held = 0;           // nodes still inside
};

struct Rope {
    static constexpr int MAXN = 96;
    enum Kind : uint8_t { GUT, NERVE };
    bool on = false, asleep = false;
    Kind kind = GUT;
    uint16_t actor = 0;
    uint32_t gen = 0, rev = 0;
    int n = 0;
    float spacing = .05f, radius = .017f, tipRadius = 0;   // tipRadius: something hangs from the last node
    float feed = 0;         // metres/s of slack still being pushed out by the belly
    float quiet = 0, age = 0, ooze = 0;
    int largeFrom = 0;      // nodes from here on are colon: thicker, darker, haustrated
    RopeEnd end[2];         // [0] owns the low indices, [1] the high ones
    Vector3 p[MAXN], v[MAXN];
    bool link[MAXN];        // node k joined to k+1
    bool out[MAXN];         // left the body
    float grime[MAXN];      // seeds radius noise
    Vector3 lo{}, hi{};     // bounds of the free nodes
    CpuMesh mesh;
    int cuts = 0;

    bool heldNode(int k) const { return k < end[0].held || k >= n - end[1].held; }
    void init(Kind k, int nodes, Rng& r);
    void step(float h, const Ground& g, const BodyCol* const* bodies, int nb, const Xform* const anchor[2], const Vector3 anchorVel[2]);
    void buildMesh();
    // Severs links near the swept blade segment. Returns a cut position.
    bool slice(Vector3 a0, Vector3 b0, Vector3 a1, Vector3 b1, float r, Vector3& at);
    void sever(int k);
};
