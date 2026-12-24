#pragma once
// The body as a solid volume. "Bind space" = actor-local, feet at origin, facing +Z, arms straight down, 1.8 m tall.
// All parts have identity rotation in bind space, so partLocal + partInfo(p).centre = bind point.
#include "core/state.h"
struct ArmorDef;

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
// Compiled from the same source file as the cross-section shader: render/shaders/anatomy.glsl.
Mat tissueAt(const BodyDef& b, PartId part, Vector3 local);
// Signed distance (approx.) to the skin (or clothes) of one part, part-local. Negative inside.
float partSdf(const BodyDef& b, PartId part, Vector3 local);
bool insidePiece(const BodyDef& b, const Piece& pc, Vector3 local);   // partSdf < 0 and on the kept side of all cuts

// Uniforms for anatomy.glsl: `uniform vec4 anat_u[3]`. Set per drawn piece; bindP = anatBind(). All zero = reference body.
struct AnatShape { Vector4 u[3]; };
AnatShape bodyShape(const BodyDef& b, PartId part);
Vector3 anatBind(const BodyDef& b, PartId part, Vector3 local);       // part-local -> normalised bind point
Vector3 tissueColor(const BodyDef& b, PartId part, Vector3 local);    // same colour as the shader; slow, for baking (0..1)

// Slices and samples. Plane as in CutPlane: dot(p, n) = d, part-local.
float crossSectionArea(const BodyDef& b, const Piece& pc, Vector3 n, float d);      // m^2 of the piece on the plane
struct SectionSample { float area = 0; float mat[MAT_COUNT]{}; Vector3 centre{}; };  // m^2 per tissue; centre of the section
SectionSample sampleSection(const BodyDef& b, const Piece& pc, Vector3 n, float d, float step = 0.012f);
// Where an organ sits (part-local centre and half extents); false for tissues that are everywhere.
struct OrganInfo { PartId part; Vector3 centre, half; };
bool organInfo(const BodyDef& b, Mat m, OrganInfo& out);

std::shared_ptr<const CpuMesh> buildFlesh(const BodyDef& b, PartId part);                   // cached
std::shared_ptr<const CpuMesh> buildArmor(const BodyDef& b, PartId part, uint16_t armorDef); // cached; null if def does not cover the part
std::shared_ptr<const CpuMesh> buildArmor(const BodyDef& b, PartId part, const ArmorDef& def); // the same for a loose definition, not cached
std::shared_ptr<const CpuMesh> applyDents(const CpuMesh& base, const std::vector<Dent>& dents);
// The body under a dent gives way by the same shape plus a little, so skin never pokes through crushed plate.
std::shared_ptr<const CpuMesh> crushFlesh(const CpuMesh& base, const std::vector<Dent>& dents);
// Rebuild a piece's meshes from (body, part, armor, cuts, dents). The host calls it after adding a dent, clients whenever a
// piece changes. Dents crush the flesh as well, also when no armour is left.
void rebuildPieceMeshes(const BodyDef& b, Piece& p);
