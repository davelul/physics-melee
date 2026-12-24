#include "anatomy/anatomy.h"
#include "anatomy/body.h"
#include <cstring>

namespace {
const float D = DEG2RAD;
const PartInfo T[PART_COUNT] = {
    // parent    centre               joint                half                  kg  swing twistMin/Max
    {P_NONE,    {0, 0.98f, 0},       {0, 0.98f, 0},       {.168f, .15f, .115f}, 11, 0, 0, 0, "bekken"},
    {P_PELVIS,  {0, 1.14f, 0},       {0, 1.06f, 0},       {.150f, .14f, .100f}, 10, 35 * D, -30 * D, 30 * D, "mage"},
    {P_BELLY,   {0, 1.35f, 0},       {0, 1.22f, 0},       {.196f, .17f, .120f}, 16, 30 * D, -35 * D, 35 * D, "bryst"},
    {P_CHEST,   {0, 1.65f, 0.01f},   {0, 1.50f, 0},       {.085f, .16f, .110f}, 5, 45 * D, -70 * D, 70 * D, "hode"},
    {P_CHEST,   {.215f, 1.30f, 0},   {.205f, 1.44f, 0},   {.060f, .19f, .060f}, 2.4f, 110 * D, -80 * D, 80 * D, "venstre overarm"},
    {P_UARM_L,  {.215f, 1.03f, 0},   {.215f, 1.16f, 0},   {.044f, .15f, .045f}, 1.6f, 145 * D, -85 * D, 85 * D, "venstre underarm"},
    {P_LARM_L,  {.215f, 0.81f, 0},   {.215f, 0.90f, 0},   {.034f, .08f, .050f}, .6f, 70 * D, -30 * D, 30 * D, "venstre hånd"},
    {P_CHEST,   {-.215f, 1.30f, 0},  {-.205f, 1.44f, 0},  {.060f, .19f, .060f}, 2.4f, 110 * D, -80 * D, 80 * D, "høyre overarm"},
    {P_UARM_R,  {-.215f, 1.03f, 0},  {-.215f, 1.16f, 0},  {.044f, .15f, .045f}, 1.6f, 145 * D, -85 * D, 85 * D, "høyre underarm"},
    {P_LARM_R,  {-.215f, 0.81f, 0},  {-.215f, 0.90f, 0},  {.034f, .08f, .050f}, .6f, 70 * D, -30 * D, 30 * D, "høyre hånd"},
    {P_PELVIS,  {.095f, 0.72f, 0},   {.095f, 0.93f, 0},   {.082f, .27f, .085f}, 8.5f, 95 * D, -40 * D, 40 * D, "venstre lår"},
    {P_THIGH_L, {.095f, 0.29f, 0},   {.095f, 0.50f, 0},   {.056f, .25f, .067f}, 3.8f, 140 * D, -20 * D, 20 * D, "venstre legg"},
    {P_SHIN_L,  {.095f, 0.045f, .05f}, {.095f, 0.09f, 0}, {.050f, .055f, .13f}, 1.1f, 45 * D, -15 * D, 15 * D, "venstre fot"},
    {P_PELVIS,  {-.095f, 0.72f, 0},  {-.095f, 0.93f, 0},  {.082f, .27f, .085f}, 8.5f, 95 * D, -40 * D, 40 * D, "høyre lår"},
    {P_THIGH_R, {-.095f, 0.29f, 0},  {-.095f, 0.50f, 0},  {.056f, .25f, .067f}, 3.8f, 140 * D, -20 * D, 20 * D, "høyre legg"},
    {P_SHIN_R,  {-.095f, 0.045f, .05f}, {-.095f, 0.09f, 0}, {.050f, .055f, .13f}, 1.1f, 45 * D, -15 * D, 15 * D, "høyre fot"},
};
bool same(const BodyDef& a, const BodyDef& b) {
    return a.seed == b.seed && a.kind == b.kind && a.height == b.height && a.bulk == b.bulk && a.palette == b.palette;
}

enum Limb { L_PELVIS, L_BELLY, L_CHEST, L_HEAD, L_UARM, L_LARM, L_HAND, L_THIGH, L_SHIN, L_FOOT };
Limb limbOf(int p) { return p < 4 ? (Limb)p : p < 10 ? (Limb)(L_UARM + (p - 4) % 3) : (Limb)(L_THIGH + (p - 10) % 3); }

void model(BodyModel& m, const BodyDef& b) {
    m = {};
    m.def = b;
    const float s = b.height / 1.8f, w = s * b.bulk;
    m.scale = {w, s, w};
    m.dist = std::min(s, w);
    const uint32_t seed = variantSeed(b);
    Rng r(seed * 31ull + (uint64_t)b.kind * 7919ull + 5);
    const float muscle = r.range(-1, 1), chub = r.f() * r.f(), jaw = r.range(-1, 1), nose = r.range(-1, 1.2f), hairRoll = r.f(), beardRoll = r.f();

    // Body type, in reference metres (they are multiplied by bulk afterwards)
    float trunk = .002f * muscle, arm = .0025f * muscle, leg = .0025f * muscle, front = .022f * chub, fat = .006f * chub, limbFat = .002f * chub;
    float hair = hairRoll < .18f ? 0 : hairRoll < .75f ? .008f : .015f, beard = beardRoll < .45f ? 0 : beardRoll < .75f ? .007f : .016f;
    float jawAdd = 0;
    switch (b.kind) {
        case AK_BRUTE: trunk = .010f; arm = .008f; leg = .003f; front = .055f; fat = .010f; limbFat = .004f; hair = hairRoll < .6f ? 0 : -.020f; jawAdd = .9f; break;
        case AK_FANATIC: trunk = -.007f; arm = -.0065f; leg = -.0075f; front = -.012f; fat = -.006f; limbFat = -.004f; hair = hairRoll < .7f ? 0 : .012f; beard = beardRoll < .5f ? 0 : .018f; jawAdd = -.7f; break;
        case AK_ARCHER: trunk = -.002f; arm *= .5f; break;
        case AK_KNIGHT: case AK_SHIELDBEARER: trunk += .002f; arm += .002f; break;
        case AK_BOSS_BUTCHER: trunk = .016f; arm = .014f; leg = .006f; front = .095f; fat = .024f; limbFat = .010f; hair = 0; beard = .009f; jawAdd = 1.1f; break;
        case AK_BOSS_TWINBLADE: trunk = -.004f; arm = 0; leg = -.001f; front = 0; fat = -.004f; limbFat = -.002f; hair = -.030f; beard = 0; jawAdd = -.3f; break;
        case AK_BOSS_KING: trunk = .003f; arm = .003f; leg = .001f; front = .012f; fat = .003f; hair = .013f; beard = .024f; jawAdd = .4f; break;
        default: break;
    }

    // Clothes: thickness, height range and surface per limb
    struct Cloth { float t, lo, hi; bool leather; uint8_t under; };
    const uint8_t SK = SURF_SKIN, CL = SURF_CLOTH, LE = SURF_LEATHER;
    const Cloth none{0, 0, 0, false, SK};
    auto cl = [&](float t, float lo = -1, float hi = 9, uint8_t under = SURF_SKIN) { return Cloth{t, lo, hi, false, under}; };
    auto le = [&](float t, float lo = -1, float hi = 9, uint8_t under = SURF_SKIN) { return Cloth{t, lo, hi, true, under}; };
    const int v = (int)(seed % 3);
    //            pelvis     belly      chest      uarm                   larm                      thigh       shin                     foot
    Cloth c[10] = {cl(.005f), cl(.005f), cl(.005f), none, cl(.004f, 1.24f), none, none, cl(.004f), le(.006f, -1, .20f, CL), le(.006f)};
    auto set = [&](Limb l, Cloth k) { c[l] = k; };
    m.belt = true;
    switch (b.kind) {
        case AK_PLAYER: set(L_UARM, cl(.004f)); set(L_LARM, v == 0 ? none : cl(.004f, .96f)); set(L_SHIN, le(.006f, -1, .34f, CL)); if (v == 1) { set(L_CHEST, le(.006f)); set(L_BELLY, le(.006f)); } break;
        case AK_PEASANT: if (v == 1) set(L_UARM, cl(.004f)); if (v == 2) set(L_FOOT, none), set(L_SHIN, cl(.004f, .26f)); break;
        case AK_RAIDER: set(L_CHEST, v ? le(.007f) : none); set(L_BELLY, le(.007f)); set(L_UARM, none); set(L_LARM, le(.004f, .94f, 1.06f)); set(L_SHIN, le(.007f, -1, .33f, CL)); break;
        case AK_SWORDSMAN: case AK_SHIELDBEARER: set(L_UARM, cl(.004f)); set(L_LARM, cl(.004f, .93f)); set(L_SHIN, le(.006f, -1, .38f, CL)); break;
        case AK_ARCHER: set(L_UARM, cl(.004f)); set(L_LARM, le(.004f, .93f, 1.09f)); set(L_CHEST, le(.005f)); set(L_SHIN, le(.005f, -1, .30f, CL)); break;
        case AK_KNIGHT: for (Limb l : {L_PELVIS, L_BELLY, L_CHEST}) set(l, cl(.007f)); set(L_UARM, cl(.006f)); set(L_LARM, cl(.005f, .92f)); break;
        case AK_BRUTE: set(L_CHEST, none); set(L_BELLY, none); set(L_UARM, none); set(L_LARM, le(.004f, .93f, 1.02f)); set(L_SHIN, cl(.004f, .20f)); set(L_FOOT, none); break;
        case AK_FANATIC: set(L_CHEST, none); set(L_BELLY, none); set(L_UARM, none); set(L_LARM, cl(.003f, .92f, 1.04f)); set(L_THIGH, cl(.004f, .74f)); set(L_SHIN, cl(.003f, -1, .22f)); set(L_FOOT, none); m.wraps = true; break;
        case AK_BOSS_BUTCHER: set(L_CHEST, le(.007f, -1, 1.37f)); set(L_BELLY, le(.007f)); set(L_PELVIS, le(.007f)); set(L_UARM, none); set(L_LARM, none); set(L_SHIN, le(.007f, -1, .36f, CL)); break;
        case AK_BOSS_TWINBLADE: set(L_CHEST, le(.004f)); set(L_BELLY, le(.004f)); set(L_UARM, none); set(L_LARM, cl(.004f, .92f, 1.10f)); set(L_SHIN, le(.005f, -1, .42f, CL)); m.wraps = true; break;
        case AK_BOSS_KING: for (Limb l : {L_PELVIS, L_BELLY, L_CHEST}) set(l, cl(.008f)); set(L_UARM, cl(.007f)); set(L_LARM, cl(.006f, .92f)); set(L_SHIN, le(.007f, -1, .40f, CL)); break;
        default: break;
    }

    // Heads, hands and feet follow bulk only partly, or a brute would look squashed
    auto squeeze = [&](float k) { return b.bulk / (1 + (b.bulk - 1) * k) - 1; };
    for (int p = 0; p < PART_COUNT; p++) {
        const Limb l = limbOf(p);
        auto& B = m.shape[p];
        const Cloth& k = c[l];
        bool trunkPart = l <= L_CHEST, legPart = l >= L_THIGH;
        float g = trunkPart ? trunk : l == L_HEAD ? 0 : legPart ? leg : arm;
        if (l == L_LARM || l == L_SHIN) g *= .7f;
        if (l == L_HAND || l == L_FOOT) g = std::clamp(g * .3f, -.002f, .003f);
        B.s = {g, trunkPart ? fat : l == L_HEAD ? .3f * fat : limbFat, l == L_BELLY ? front : l < L_BELLY || l == L_CHEST ? front * .8f : 0,
               l == L_HEAD ? squeeze(.35f) : l == L_HAND ? squeeze(.6f) : l == L_FOOT ? squeeze(.7f) : 0};
        B.o = {k.t, k.lo, k.hi, k.leather ? 1.f : 0.f};
        if (k.t <= 0) B.o = {0, 1, 0, 0};
        if (l == L_HEAD) { B.o = {0, 1, 0, 0}; B.f = {std::clamp(jaw * .6f + jawAdd, -1.f, 1.5f), nose, hair, beard}; }
        const float out = std::max(0.f, B.s.x) + k.t + .030f + (l == L_HEAD ? fabsf(B.f.z) + B.f.w : 0);
        m.box[p] = (T[p].half + Vector3{out, out, out + std::max(0.f, B.s.z)}) * m.scale;
        m.dress[p] = k.leather ? LE : CL;
        m.under[p] = l == L_HEAD ? (uint8_t)SURF_FACE : k.under;
        m.cloth[p] = k.t <= 0 ? 0 : k.leather ? .0012f : .0030f;
    }
}
}  // namespace

const BodyModel& bodyModel(const BodyDef& b) {
    constexpr int N = 32;
    thread_local BodyModel cache[N];
    thread_local uint32_t clock = 0, used[N]{};
    thread_local const BodyModel* last = nullptr;
    if (last && same(last->def, b)) return *last;
    int old = 0;
    for (int k = 0; k < N; k++) {
        if (used[k] && same(cache[k].def, b)) { used[k] = ++clock; return *(last = &cache[k]); }
        if (used[k] < used[old]) old = k;
    }
    model(cache[old], b);
    used[old] = ++clock;
    return *(last = &cache[old]);
}

const PartInfo& partInfo(PartId p) { return T[p]; }
PartInfo partInfo(const BodyDef& b, PartId p) {
    PartInfo i = T[p];
    float s = b.height / 1.8f, w = s * b.bulk;
    i.centre = i.centre * Vector3{w, s, s}; i.joint = i.joint * Vector3{w, s, s};
    i.half = i.half * Vector3{w, s, w};
    i.mass *= s * b.bulk * b.bulk;
    return i;
}

float partSdf(const BodyDef& b, PartId part, Vector3 q) {
    const BodyModel& m = bodyModel(b);
    // Far outside: a box distance is enough
    const Vector3& h = m.box[part];
    float far2 = 0;
    for (float e : {fabsf(q.x) - h.x, fabsf(q.y) - h.y, fabsf(q.z) - h.z}) if (e > 0) far2 += e * e;
    if (far2 > .06f * .06f) return sqrtf(far2);
    field::vec2 lat;
    return field::anat_solid(field::anat_squeeze(toBind(m, part, q), part, m.shape[part].s.w), part, m.shape[part], lat) * m.dist;
}
Mat tissueAt(const BodyDef& b, PartId part, Vector3 q) {
    const BodyModel& m = bodyModel(b);
    const Vector3& h = m.box[part];
    if (fabsf(q.x) > h.x || fabsf(q.y) > h.y || fabsf(q.z) > h.z) return M_NONE;
    const auto& B = m.shape[part];
    field::vec3 p = field::anat_squeeze(toBind(m, part, q), part, B.s.w);
    field::vec2 lat;
    if (field::anat_solid(p, part, B, lat) >= 0) return M_NONE;
    if (lat.x >= 0) lat.x = -1e-6f;       // rounding between solid and skin distance
    return (Mat)(field::anat_inside(p, part, B, lat) & 31);
}
bool insidePiece(const BodyDef& b, const Piece& pc, Vector3 q) {
    for (auto& c : pc.cuts) if (dot(q, c.n) > c.d) return false;
    return partSdf(b, pc.part, q) < 0;
}

AnatShape bodyShape(const BodyDef& b, PartId part) {
    AnatShape s;
    static_assert(sizeof(field::anat_B) == sizeof(AnatShape));
    std::memcpy(&s, &bodyModel(b).shape[part], sizeof s);
    return s;
}
Vector3 anatBind(const BodyDef& b, PartId part, Vector3 l) { return toBind(bodyModel(b), part, l).rl(); }
Vector3 tissueColor(const BodyDef& b, PartId part, Vector3 l) {
    const BodyModel& m = bodyModel(b);
    float gloss = 0;
    return field::anat_colorB(toBind(m, part, l), part, m.shape[part], 0, gloss).rl();
}

// ------------------------------------------------------------------------------- planes
namespace {
void planeFrame(Vector3 n, Vector3& u, Vector3& v) {
    u = normalize(fabsf(n.y) < .9f ? cross(Vector3{0, 1, 0}, n) : cross(Vector3{1, 0, 0}, n));
    v = cross(n, u);
}
template <class F> void overSection(const BodyDef& b, const Piece& pc, Vector3 n, float d, float step, F&& f) {
    n = normalize(n);
    Vector3 u, v; planeFrame(n, u, v);
    Vector3 lo, hi;
    if (pc.flesh) pc.flesh->bounds(lo, hi);
    else { hi = partInfo(b, pc.part).half * 1.2f; lo = Vector3Negate(hi); }
    Vector3 c = (lo + hi) * .5f, h = (hi - lo) * .5f;
    float off = d - dot(c, n);
    if (fabsf(off) > fabsf(n.x) * h.x + fabsf(n.y) * h.y + fabsf(n.z) * h.z) return;
    c += n * off;
    float ru = fabsf(u.x) * h.x + fabsf(u.y) * h.y + fabsf(u.z) * h.z, rv = fabsf(v.x) * h.x + fabsf(v.y) * h.y + fabsf(v.z) * h.z;
    int nu = std::min(64, (int)ceilf(ru / step)), nv = std::min(64, (int)ceilf(rv / step));
    float su = ru / std::max(nu, 1), sv = rv / std::max(nv, 1);
    for (int j = -nv; j < nv; j++) for (int i = -nu; i < nu; i++) {
        Vector3 p = c + u * ((i + .5f) * su) + v * ((j + .5f) * sv);
        if (p.x < lo.x || p.y < lo.y || p.z < lo.z || p.x > hi.x || p.y > hi.y || p.z > hi.z) continue;
        bool kept = true;
        for (auto& k : pc.cuts) if (dot(p, k.n) > k.d + 1e-5f) { kept = false; break; }
        if (kept) f(p, su * sv);
    }
}
}  // namespace
// Exact for the mesh: sum the signed area swept by the plane's outline, no triangulation needed.
float crossSectionArea(const BodyDef& b, const Piece& pc, Vector3 n, float d) {
    if (!pc.flesh) { SectionSample s = sampleSection(b, pc, n, d); return s.area; }
    n = normalize(n);
    Vector3 u, v; planeFrame(n, u, v);
    const CpuMesh& m = *pc.flesh;
    float area = 0;
    Vector3 o{}; bool have = false;
    for (size_t t = 0; t + 2 < m.i.size(); t += 3) {
        Vector3 p[3]; float s[3]; int up = 0;
        for (int k = 0; k < 3; k++) { p[k] = m.v[m.i[t + k]].p; s[k] = dot(p[k], n) - d; up += s[k] > 0; }
        if (up == 0 || up == 3) continue;
        int k = 0;
        while ((s[k] > 0) != (up == 1)) k++;
        int a = (k + 1) % 3, c = (k + 2) % 3;
        Vector3 q0 = lerp(p[k], p[a], s[k] / (s[k] - s[a])), q1 = lerp(p[k], p[c], s[k] / (s[k] - s[c]));
        if (up != 1) std::swap(q0, q1);
        if (!have) { o = q0; have = true; }
        q0 -= o; q1 -= o;
        area += (dot(q0, u) * dot(q1, v) - dot(q1, u) * dot(q0, v)) * .5f;
    }
    return fabsf(area);
}
SectionSample sampleSection(const BodyDef& b, const Piece& pc, Vector3 n, float d, float step) {
    SectionSample s;
    overSection(b, pc, n, d, std::max(step, .003f), [&](Vector3 p, float a) {
        Mat m = tissueAt(b, pc.part, p);
        if (m == M_NONE) return;
        s.area += a; s.mat[m] += a; s.centre += p * a;
    });
    if (s.area > 0) s.centre = s.centre / s.area;
    return s;
}

bool organInfo(const BodyDef& b, Mat m, OrganInfo& out) {
    struct O { Mat m; PartId p; Vector3 c, h; };
    static const O o[] = {
        {M_BRAIN, P_HEAD, {0, 1.712f, 0}, {.062f, .070f, .080f}},
        {M_EYE, P_HEAD, {.031f, 1.682f, .076f}, {.013f, .013f, .013f}},
        {M_LUNG, P_CHEST, {-.070f, 1.345f, -.005f}, {.050f, .095f, .070f}},
        {M_HEART, P_CHEST, {.016f, 1.322f, .032f}, {.047f, .050f, .038f}},
        {M_LIVER, P_BELLY, {-.052f, 1.225f, .016f}, {.085f, .050f, .070f}},
        {M_STOMACH, P_BELLY, {.052f, 1.200f, .024f}, {.045f, .056f, .038f}},
        {M_GUT, P_BELLY, {0, 1.08f, .025f}, {.100f, .090f, .055f}},
        {M_KIDNEY, P_BELLY, {.060f, 1.135f, -.032f}, {.024f, .045f, .020f}},
    };
    for (auto& e : o) if (e.m == m) {
        const BodyModel& bm = bodyModel(b);
        out = {e.p, fromBind(bm, e.p, field::vec3(e.c)), e.h * bm.scale};
        return true;
    }
    return false;
}

void rebuildPieceMeshes(const BodyDef& b, Piece& p) {
    auto cut = [&](std::shared_ptr<const CpuMesh> m, uint8_t cap) {
        if (m) for (auto& c : p.cuts) m = std::make_shared<CpuMesh>(splitMesh(*m, c.n, c.d, cap).below);
        return m && m->empty() ? nullptr : m;
    };
    auto body = buildFlesh(b, p.part);
    p.flesh = cut(p.dents.empty() ? body : crushFlesh(*body, p.dents), SURF_CAP);
    p.armorMesh = nullptr;
    if (p.armor) if (auto a = buildArmor(b, p.part, p.armor)) p.armorMesh = cut(p.dents.empty() ? a : applyDents(*a, p.dents), SURF_METAL_CAP);
    p.meshRev++;
}
