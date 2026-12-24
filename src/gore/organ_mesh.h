#pragma once
// Procedural innards. Every shape is one or more closed meshes with a flat tint each; creases live in Vtx::shade.
#include "anatomy/anatomy.h"

enum OrganKind : uint8_t {
    OG_BRAIN_L, OG_BRAIN_R, OG_EYE_L, OG_EYE_R, OG_TONGUE,
    OG_HEART, OG_LUNG_L, OG_LUNG_R,
    OG_LIVER, OG_STOMACH, OG_SPLEEN, OG_KIDNEY_L, OG_KIDNEY_R,
    OG_UNIQUE,                                     // everything above exists once per body
    OG_RIB = OG_UNIQUE, OG_VERTEBRA, OG_SPLINTER, OG_TOOTH, OG_SKULL, OG_CHUNK, OG_BRAINBIT, OG_METAL,
    OG_COUNT
};
struct OrganShape {
    static constexpr int PARTS = 3;
    std::shared_ptr<const CpuMesh> mesh[PARTS];
    Color tint[PARTS]{};
    int parts = 0;
    Color cap{};                                   // colour of a fresh cut through it
    Vector3 half{.01f, .01f, .01f};
    float soft = 0;                                // 0 rigid (bone) .. 1 (liver)
    bool wet = true;
};
constexpr int OG_VARIANTS = 4;
const OrganShape& organShape(OrganKind k, int variant);
// Cuts all parts by dot(p,n)=d. Both results are recentred; offA/offB = their centres in the original frame.
bool sliceOrgan(const OrganShape& s, Vector3 n, float d, OrganShape& below, OrganShape& above, Vector3& offB, Vector3& offA);

struct OrganSite { OrganKind kind; PartId part; Vector3 bind; float r; };
const OrganSite* organSites(int& count);           // reference body (1.8 m), bind space
// The whole-organ centre in part-local space for this body.
Vector3 organLocal(const BodyDef& b, const OrganSite& s);

// Closed tube through pts. `ring` sides. Appends to m (does not clear). shade per point optional.
void appendTube(CpuMesh& m, const Vector3* pts, const float* rad, const uint8_t* shade, int n, int ring, uint8_t surf);
void smoothNormals(CpuMesh& m);
