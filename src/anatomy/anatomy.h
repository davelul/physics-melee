#pragma once
// The body as a solid volume. "Bind space" = actor-local, feet at origin, facing +Z, arms straight down, 1.8 m tall.
// All parts have identity rotation in bind space, so partLocal + partInfo(p).centre = bind point.
#include "core/state.h"

struct PartInfo {
    PartId parent;        // P_NONE for the pelvis
    Vector3 centre;       // origin of the part's local frame in bind space
    Vector3 joint;        // joint to the parent, bind space
    Vector3 half;         // rough half extents
    float mass;           // kg
    float swing, twistMin, twistMax;  // joint limits (radians)
    const char* name;
};
// Reference proportions (height 1.8, bulk 1).
const PartInfo& partInfo(PartId p);
// Same, scaled for a body.
PartInfo partInfo(const BodyDef& b, PartId p);

// Which tissue is at this point? M_NONE outside the body. p = part-local.
// MUST match anatomyColor() in render/shaders/anatomy.glsl.
Mat tissueAt(const BodyDef& b, PartId part, Vector3 local);
// Signed distance (approx.) to the skin of one part, part-local. Negative inside.
float partSdf(const BodyDef& b, PartId part, Vector3 local);
bool insidePiece(const BodyDef& b, const Piece& pc, Vector3 local);   // partSdf < 0 and on the kept side of all cuts

std::shared_ptr<const CpuMesh> buildFlesh(const BodyDef& b, PartId part);                   // cached
std::shared_ptr<const CpuMesh> buildArmor(const BodyDef& b, PartId part, uint16_t armorDef); // null if def does not cover the part
std::shared_ptr<const CpuMesh> applyDents(const CpuMesh& base, const std::vector<Dent>& dents);
// Rebuild a piece's meshes from (body, part, armor, cuts, dents). Used by network clients.
void rebuildPieceMeshes(const BodyDef& b, Piece& p);
