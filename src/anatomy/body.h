#pragma once
// Internal to src/anatomy: a BodyDef turned into numbers, looked up from a small per-thread cache.
#include "anatomy/anatomy.h"
#include "anatomy/field.h"

struct BodyModel {
    BodyDef def;
    Vector3 scale;                    // part-local = (bind - centre) * scale
    float dist;                       // field distances -> metres, conservative
    field::anat_B shape[PART_COUNT];
    uint8_t dress[PART_COUNT];        // Surf of the clothed region
    uint8_t under[PART_COUNT];        // Surf of the rest of the part
    bool belt = false, wraps = false;
    float cloth[PART_COUNT];          // looseness of the cloth (wrinkle depth, m)
};
const BodyModel& bodyModel(const BodyDef& b);
inline field::vec3 toBind(const BodyModel& m, PartId p, Vector3 l) {
    const Vector3 c = partInfo(p).centre;
    return {l.x / m.scale.x + c.x, l.y / m.scale.y + c.y, l.z / m.scale.z + c.z};
}
inline Vector3 fromBind(const BodyModel& m, PartId p, field::vec3 q) {
    const Vector3 c = partInfo(p).centre;
    return {(q.x - c.x) * m.scale.x, (q.y - c.y) * m.scale.y, (q.z - c.z) * m.scale.z};
}
// Shared mesh helper: smooth normals across vertices that sit on the same spot; creaseCos splits sharp edges by weight.
void smoothNormals(CpuMesh& m, float creaseCos = -1);
