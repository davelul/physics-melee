#include "anatomy/anatomy.h"
#include <map>
#include <mutex>
#include <tuple>

namespace {
const float D = DEG2RAD;
const PartInfo T[PART_COUNT] = {
    // parent    centre               joint                half                  kg  swing twistMin/Max
    {P_NONE,    {0, 0.98f, 0},       {0, 0.98f, 0},       {.165f, .10f, .115f}, 11, 0, 0, 0, "bekken"},
    {P_PELVIS,  {0, 1.14f, 0},       {0, 1.06f, 0},       {.150f, .11f, .105f}, 10, 35 * D, -30 * D, 30 * D, "mage"},
    {P_BELLY,   {0, 1.35f, 0},       {0, 1.22f, 0},       {.180f, .15f, .120f}, 16, 30 * D, -35 * D, 35 * D, "bryst"},
    {P_CHEST,   {0, 1.65f, 0.01f},   {0, 1.50f, 0},       {.080f, .15f, .100f}, 5, 45 * D, -70 * D, 70 * D, "hode"},
    {P_CHEST,   {.215f, 1.30f, 0},   {.205f, 1.44f, 0},   {.052f, .17f, .055f}, 2.4f, 110 * D, -80 * D, 80 * D, "venstre overarm"},
    {P_UARM_L,  {.215f, 1.03f, 0},   {.215f, 1.16f, 0},   {.042f, .15f, .044f}, 1.6f, 145 * D, -85 * D, 85 * D, "venstre underarm"},
    {P_LARM_L,  {.215f, 0.81f, 0},   {.215f, 0.90f, 0},   {.028f, .10f, .048f}, .6f, 70 * D, -30 * D, 30 * D, "venstre hånd"},
    {P_CHEST,   {-.215f, 1.30f, 0},  {-.205f, 1.44f, 0},  {.052f, .17f, .055f}, 2.4f, 110 * D, -80 * D, 80 * D, "høyre overarm"},
    {P_UARM_R,  {-.215f, 1.03f, 0},  {-.215f, 1.16f, 0},  {.042f, .15f, .044f}, 1.6f, 145 * D, -85 * D, 85 * D, "høyre underarm"},
    {P_LARM_R,  {-.215f, 0.81f, 0},  {-.215f, 0.90f, 0},  {.028f, .10f, .048f}, .6f, 70 * D, -30 * D, 30 * D, "høyre hånd"},
    {P_PELVIS,  {.095f, 0.72f, 0},   {.095f, 0.93f, 0},   {.082f, .25f, .085f}, 8.5f, 95 * D, -40 * D, 40 * D, "venstre lår"},
    {P_THIGH_L, {.095f, 0.29f, 0},   {.095f, 0.50f, 0},   {.055f, .23f, .060f}, 3.8f, 140 * D, -20 * D, 20 * D, "venstre legg"},
    {P_SHIN_L,  {.095f, 0.045f, .05f}, {.095f, 0.09f, 0}, {.045f, .045f, .13f}, 1.1f, 45 * D, -15 * D, 15 * D, "venstre fot"},
    {P_PELVIS,  {-.095f, 0.72f, 0},  {-.095f, 0.93f, 0},  {.082f, .25f, .085f}, 8.5f, 95 * D, -40 * D, 40 * D, "høyre lår"},
    {P_THIGH_R, {-.095f, 0.29f, 0},  {-.095f, 0.50f, 0},  {.055f, .23f, .060f}, 3.8f, 140 * D, -20 * D, 20 * D, "høyre legg"},
    {P_SHIN_R,  {-.095f, 0.045f, .05f}, {-.095f, 0.09f, 0}, {.045f, .045f, .13f}, 1.1f, 45 * D, -15 * D, 15 * D, "høyre fot"},
};
}  // namespace

const PartInfo& partInfo(PartId p) { return T[p]; }
PartInfo partInfo(const BodyDef& b, PartId p) {
    PartInfo i = T[p];
    float s = b.height / 1.8f, w = s * b.bulk;
    i.centre = i.centre * Vector3{w, s, s}; i.joint = i.joint * Vector3{w, s, s};
    i.half = i.half * Vector3{w, s, w};
    i.mass *= s * b.bulk * b.bulk;
    return i;
}
// SKELETON: every part is an ellipsoid with a bone in the middle. The anatomy agent replaces this.
float partSdf(const BodyDef& b, PartId part, Vector3 q) {
    Vector3 h = partInfo(b, part).half;
    float k = length(q / h);
    return (k - 1) * std::min({h.x, h.y, h.z});
}
Mat tissueAt(const BodyDef& b, PartId part, Vector3 q) {
    float d = partSdf(b, part, q);
    if (d > 0) return M_NONE;
    if (d > -0.004f) return M_SKIN;
    if (d > -0.010f) return M_FAT;
    float r = sqrtf(q.x * q.x + q.z * q.z);
    if (part == P_HEAD && q.y > 0) return d > -0.022f ? M_BONE : M_BRAIN;
    if (part == P_BELLY) return d > -0.03f ? M_MUSCLE : M_GUT;
    return r < 0.008f ? M_MARROW : r < 0.016f ? M_BONE : M_MUSCLE;
}
bool insidePiece(const BodyDef& b, const Piece& pc, Vector3 q) {
    for (auto& c : pc.cuts) if (dot(q, c.n) > c.d) return false;
    return partSdf(b, pc.part, q) < 0;
}
std::shared_ptr<const CpuMesh> buildFlesh(const BodyDef& b, PartId part) {
    static std::mutex mx;
    static std::map<std::tuple<int, uint32_t, float, float, int>, std::shared_ptr<const CpuMesh>> cache;
    std::scoped_lock l(mx);
    auto& e = cache[{(int)b.kind, b.seed, b.height, b.bulk, (int)part}];
    if (!e) e = std::make_shared<CpuMesh>(meshEllipsoid(partInfo(b, part).half, 20, 14, SURF_SKIN));
    return e;
}
std::shared_ptr<const CpuMesh> buildArmor(const BodyDef&, PartId, uint16_t) { return nullptr; }
std::shared_ptr<const CpuMesh> applyDents(const CpuMesh& base, const std::vector<Dent>& dents) {
    auto m = std::make_shared<CpuMesh>(base);
    for (auto& d : dents) for (auto& v : m->v) {
        float r = length(v.p - d.pos) / d.radius;
        if (r < 1) v.p += d.dir * (d.depth * (1 - r * r) * (1 - r * r));
    }
    return m;
}
void rebuildPieceMeshes(const BodyDef& b, Piece& p) {
    auto cut = [&](std::shared_ptr<const CpuMesh> m, uint8_t cap) {
        if (m) for (auto& c : p.cuts) m = std::make_shared<CpuMesh>(splitMesh(*m, c.n, c.d, cap).below);
        return m && m->empty() ? nullptr : m;
    };
    p.flesh = cut(buildFlesh(b, p.part), SURF_CAP);
    p.armorMesh = nullptr;
    if (p.armor) if (auto a = buildArmor(b, p.part, p.armor)) p.armorMesh = cut(p.dents.empty() ? a : applyDents(*a, p.dents), SURF_METAL_CAP);
    p.meshRev++;
}
