#pragma once
// Mesh toolkit for scenery, props and weapons. Every function returns closed, outward-wound meshes unless it says so.
// Shapes are authored as loose triangles; Soup::done() welds them, fixes winding per component and splits normals by crease angle.
#include <functional>
#include <vector>
#include "cut/mesh.h"

namespace mk {
using V2 = Vector2;
using V3 = Vector3;
using Ring = std::vector<V3>;

class Soup {
public:
    void tri(V3 a, V3 b, V3 c, uint8_t surf, uint8_t shade = 128);
    void quad(V3 a, V3 b, V3 c, V3 d, uint8_t surf, uint8_t shade = 128);
    // Skin between consecutive rings of equal size. closed = last ring joins the first.
    void loft(const std::vector<Ring>& rings, uint8_t surf, uint8_t shade = 128, bool caps = true, bool closed = false);
    void cap(const Ring& r, bool flip, uint8_t surf, uint8_t shade = 128);   // planar, may be concave
    CpuMesh done(float creaseDeg = 35, bool fixWinding = true) const;
private:
    struct T { V3 p[3]; uint8_t surf, shade; };
    std::vector<T> t;
};

Quaternion quatTo(V3 up);                                   // local +Y -> up
inline Quaternion quatAxis(V3 axis, float a) { return QuaternionFromAxisAngle(axis, a); }
inline Xform at(V3 p) { return {p, {0, 0, 0, 1}}; }
inline Xform at(V3 p, float yaw) { return {p, quatYaw(yaw)}; }
inline Xform at(V3 p, Quaternion q) { return {p, q}; }

// profile = (radius, y) from bottom to top. Radius 0 closes on the axis, otherwise the end is capped flat.
CpuMesh lathe(const std::vector<V2>& profile, int seg, uint8_t surf, float crease = 35, float phase = 0, float sx = 1, float sz = 1, uint8_t shade = 128);
CpuMesh cyl(float r, float y0, float y1, int seg, uint8_t surf, float bevel = 0, uint8_t shade = 128);
CpuMesh box(V3 half, float bevel, uint8_t surf, uint8_t shade = 128);                    // chamfered
CpuMesh stone(V3 half, float bevel, Rng& r, float jitter, uint8_t surf = SURF_STONE, float chip = .35f);  // chipped block
CpuMesh extrude(const std::vector<V2>& poly, float z0, float z1, float bevel, uint8_t surf, float crease = 35, uint8_t shade = 128);
CpuMesh tube(const std::vector<V3>& path, const std::vector<float>& radius, int seg, uint8_t surf, bool closed = false, float crease = 50, uint8_t shade = 128);
CpuMesh tube(const std::vector<V3>& path, float radius, int seg, uint8_t surf, bool closed = false, uint8_t shade = 128);
CpuMesh chain(V3 a, V3 b, float link, float r, uint8_t surf = SURF_METAL, float sag = 0);
CpuMesh ball(V3 r, int seg, int rings, uint8_t surf, uint8_t shade = 128);
CpuMesh cone(V3 a, V3 b, float r, int seg, uint8_t surf, float crease = 30, uint8_t shade = 128);         // spike a -> b
CpuMesh rock(V3 r, int detail, Rng& rng, float rough, uint8_t surf = SURF_STONE);        // faceted boulder

std::vector<V3> bezier(V3 a, V3 b, V3 c, V3 d, int n);
std::vector<V3> spline(const std::vector<V3>& p, int perSeg);

void tint(CpuMesh& m, float mul);
void tintBy(CpuMesh& m, const std::function<float(const Vtx&)>& mul);                    // multiplies Vtx::shade
void warp(CpuMesh& m, const std::function<V3(V3)>& f);                                   // moves vertices, recomputes flat-ish normals
void setSurf(CpuMesh& m, uint8_t surf);
void recalcNormals(CpuMesh& m, float creaseDeg, bool fixWinding = true);
CpuMesh moved(const CpuMesh& m, const Xform& x);
CpuMesh scaled(CpuMesh m, V3 s);
CpuMesh operator+(CpuMesh a, const CpuMesh& b);

// Occlusion from a coarse voxelisation of the mesh itself, multiplied into Vtx::shade. ground: occlude below this height.
void bakeOcclusion(CpuMesh& m, float cell, float reach, float strength);
}  // namespace mk
