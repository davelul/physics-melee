#pragma once
// Cheap collision queries for cosmetic particles: static arena in a 2D grid, and bodies as cut ellipsoids.
#include <vector>
#include "core/state.h"
struct ArenaDef;

struct Contact { Vector3 n; float dist; };   // unit normal out of the surface, signed distance from the query point to it

class Ground {
public:
    void build(const ArenaDef& a);
    // First hit of the segment a->b. Shapes that already contain `a` are ignored.
    bool sweep(Vector3 a, Vector3 b, Vector3& hit, Vector3& n) const;
    // All surfaces closer than r to p (at most `max`).
    int contacts(Vector3 p, float r, Contact* out, int max) const;
    bool inside(Vector3 p) const { return p.x > lo && p.z > lo && p.x < -lo && p.z < -lo; }
private:
    enum Kind : uint8_t { BOX, CYL, TRI };
    struct Item { Kind kind; Vector3 c, ax, ay, az, h; Vector3 blo, bhi; };  // TRI: ax, ay, az = corners, c = normal
    std::vector<Item> items;
    std::vector<uint32_t> start, refs;
    std::vector<float> top;
    float lo = -1; int n = 0;
    int cell(float v) const { return std::clamp((int)floorf(v - lo), 0, n - 1); }
};

struct BodyCol {
    Xform x; Vector3 half; float rad = 0; Vector3 vel{}, ang{};
    uint32_t id = 0; uint16_t actor = 0; PartId part = P_PELVIS;
    const std::vector<CutPlane>* cuts = nullptr;
    Vector3 velAt(Vector3 p) const { return vel + cross(ang, p - x.pos); }
    // Pushes a sphere out of the remaining part of the ellipsoid.
    bool push(Vector3& p, float r, Vector3& n) const;
};
