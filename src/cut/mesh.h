#pragma once
#include <cstdint>
#include <vector>
#include "core/ids.h"
#include "core/vec.h"

// Vertex::surf tells the shader how to shade a triangle.
enum Surf : uint8_t {
    SURF_SKIN = 0,   // outer body surface
    SURF_CAP = 1,    // fresh cross-section: shaded per pixel from the anatomy field
    SURF_CLOTH = 2, SURF_LEATHER = 3, SURF_METAL = 4, SURF_WOOD = 5, SURF_BONE = 6, SURF_MAIL = 7,
    SURF_METAL_CAP = 8, SURF_FACE = 9, SURF_HAIR = 10, SURF_STONE = 11, SURF_GOLD = 12, SURF_GLOW = 13,
};
struct Vtx {
    Vector3 p{}, n{0, 1, 0};
    uint8_t surf = 0;
    uint8_t shade = 128;   // baked tint/occlusion, 128 = neutral
};
struct CpuMesh {
    std::vector<Vtx> v;
    std::vector<uint32_t> i;    // triangles, CCW seen from outside; closed and manifold
    bool empty() const { return i.empty(); }
    float volume() const;
    Vector3 centroid() const;   // volume centroid
    void bounds(Vector3& lo, Vector3& hi) const;
    void append(const CpuMesh& o, const Xform& x = {});
};
// Simple closed primitives
CpuMesh meshBox(Vector3 half, uint8_t surf);
CpuMesh meshEllipsoid(Vector3 r, int seg, int rings, uint8_t surf);

struct SplitResult {
    CpuMesh below, above;   // dot(p,n) <= d  /  > d
    float capArea = 0;
    bool split = false;     // false: the plane missed (everything is on one side)
};
// Cuts a closed mesh by a plane and closes both halves. Handles concave loops and holes (rings).
SplitResult splitMesh(const CpuMesh& m, Vector3 n, float d, uint8_t capSurf);
