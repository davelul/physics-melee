#pragma once
// Internal to src/anatomy: a BodyDef turned into numbers, looked up from a small per-thread cache.
#include "anatomy/anatomy.h"
#include "anatomy/field.h"

struct BodyModel {
    BodyDef def;
    Vector3 scale;                    // part-local = (bind - centre) * scale
    float dist;                       // field distances -> metres, conservative
    Vector3 box[PART_COUNT];          // half extents that surely hold the part, bellies and beards included
    field::anat_B shape[PART_COUNT];
    uint8_t dress[PART_COUNT];        // Surf of the clothed region
    uint8_t under[PART_COUNT];        // Surf of the rest of the part
    bool belt = false, wraps = false;
    float cloth[PART_COUNT];          // looseness of the cloth (wrinkle depth, m)
};
// Enough faces for a crowd, few enough that the mesh cache keeps hitting when the next wave spawns.
inline uint32_t variantSeed(const BodyDef& b) { return b.seed % 40; }
const BodyModel& bodyModel(const BodyDef& b);
inline field::vec3 toBind(const BodyModel& m, PartId p, Vector3 l) {
    const Vector3 c = partInfo(p).centre;
    return {l.x / m.scale.x + c.x, l.y / m.scale.y + c.y, l.z / m.scale.z + c.z};
}
inline Vector3 fromBind(const BodyModel& m, PartId p, field::vec3 q) {
    const Vector3 c = partInfo(p).centre;
    return {(q.x - c.x) * m.scale.x, (q.y - c.y) * m.scale.y, (q.z - c.z) * m.scale.z};
}
// The solver works on the left side, in squeezed bind space; this takes a point to the part's own space and side.
inline bool isRight(PartId p) { return (p >= P_UARM_R && p <= P_HAND_R) || (p >= P_THIGH_R && p <= P_FOOT_R); }
inline Vector3 shapeToLocal(const BodyModel& m, PartId part, field::vec3 b) {
    const float w = 1 + m.shape[part].s.w, cx = part < P_UARM_L ? 0 : part < P_THIGH_L ? .215f : .095f;
    b.x = cx + (b.x - cx) / w; b.z = b.z / w;
    if (isRight(part)) b.x = -b.x;
    return fromBind(m, part, b);
}
// Rays from the inside of a part to its surface
struct Skin {
    int left; const field::anat_B& B;
    float solid(field::vec3 p) const { field::vec2 l; return field::anat_solid(p, left, B, l); }
    float shoot(field::vec3 o, field::vec3 dir, float guess = 0) const;
};
// Shared mesh helper: smooth normals across vertices that sit on the same spot; creaseCos splits sharp edges by weight.
void smoothNormals(CpuMesh& m, float creaseCos = -1);
