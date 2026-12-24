#include "sim/damage.h"
#include "sim/world_impl.h"

void CombatDeleter::operator()(CombatState* c) const { delete c; }
CombatPtr makeCombat() { return CombatPtr(new CombatState); }
CombatState& combatOf(SimWorld& w) { return *w.im->combat; }

// ------------------------------------------------------------------------------- material tables
float tissueCost(Mat m) {
    switch (m) {
    case M_SKIN: return .55f;
    case M_FAT: return .09f;
    case M_MUSCLE: return .25f;
    case M_BONE: return 2.3f;
    case M_MARROW: return .3f;
    case M_SPINE: return 1.2f;
    case M_HEART: return .14f;
    case M_ARTERY: return .15f;
    case M_LIVER: case M_KIDNEY: return .08f;
    default: return .05f;
    }
}
float toughness(const Actor& a) {
    switch (a.body.kind) {
    case AK_PLAYER: return 2.f;
    case AK_BRUTE: return 1.15f;
    case AK_BOSS_BUTCHER: case AK_BOSS_TWINBLADE: return 1.7f;
    case AK_BOSS_KING: return 2.f;
    default: return 1;
    }
}
// One unlucky blow to the head or the heart should not end a player's evening: those take half as much from each.
static float frail(SimWorld& w, const Piece& p) {
    const Actor* a = p.attached ? w.st.actor(p.actor) : nullptr;
    return a && a->alive && a->player >= 0 ? .5f : 1.f;
}
namespace {
struct ArmorMat { float perMm, stab, cutPass, bluntPass, dent; };   // J per mm of thickness and unit hardness
ArmorMat armorMat(Mat m) {
    switch (m) {
    case M_CLOTH: return {5, .8f, .7f, .88f, 0};
    case M_LEATHER: return {9, .6f, .55f, .8f, 0};
    case M_MAIL: return {14, .38f, .45f, .8f, 0};
    case M_IRON: return {65, .55f, .22f, .52f, 1};
    case M_STEEL: return {77, .5f, .18f, .46f, 1};
    case M_GOLD: return {35, .5f, .25f, .45f, 1.3f};
    case M_BONE: return {9, .7f, .4f, .55f, .3f};
    case M_HORN: return {11, .7f, .4f, .55f, .3f};
    default: return {20, .7f, .4f, .6f, .5f};
    }
}
// Joule that break the bone inside at once. Lighter blows add up.
const float BONE_LIMIT[PART_COUNT] = {150, 1e9f, 85, 80, 50, 38, 22, 50, 38, 22, 125, 70, 40, 125, 70, 40};
float rayMesh(const CpuMesh& m, Vector3 o, Vector3 d) {   // hit distance along unit d, or 1e9
    float best = 1e9f;
    for (size_t k = 0; k + 2 < m.i.size(); k += 3) {
        Vector3 a = m.v[m.i[k]].p, e1 = m.v[m.i[k + 1]].p - a, e2 = m.v[m.i[k + 2]].p - a;
        Vector3 h = cross(d, e2); float det = dot(e1, h);
        if (fabsf(det) < 1e-12f) continue;
        float f = 1 / det; Vector3 s = o - a; float u = f * dot(s, h);
        if (u < 0 || u > 1) continue;
        Vector3 q = cross(s, e1); float v = f * dot(d, q);
        if (v < 0 || u + v > 1) continue;
        float t = f * dot(e2, q);
        if (t > 0 && t < best) best = t;
    }
    return best;
}
bool isSpillable(int m) {
    return m == M_BRAIN || m == M_LUNG || m == M_HEART || m == M_LIVER || m == M_STOMACH || m == M_GUT || m == M_KIDNEY;
}
}  // namespace

// ------------------------------------------------------------------------------- geometry
const BodyDef& bodyOf(SimWorld& w, const Piece& p) {
    static const BodyDef def;
    const Actor* a = w.st.actor(p.actor);
    return a ? a->body : def;
}
PieceInj& injOf(CombatState& c, const Piece& p) {
    PieceInj& in = c.inj[p.id];
    if (!in.bounds || in.meshRev != p.meshRev) {
        in.bounds = true; in.meshRev = p.meshRev;
        if (p.flesh) p.flesh->bounds(in.lo, in.hi);
        in.mid = (in.lo + in.hi) * .5f;
        in.radius = length(in.hi - in.lo) * .5f;
        in.mass = p.flesh ? std::max(.05f, p.flesh->volume() * 1050) : .05f;
    }
    return in;
}
float pieceSdf(const BodyDef& b, const Piece& p, Vector3 q) {
    float d = partSdf(b, p.part, q);
    for (auto& c : p.cuts) d = std::max(d, dot(q, c.n) - c.d);
    return d;
}
Vector3 skinNormal(const BodyDef& b, const Piece& p, Vector3 q) {
    const float h = .004f;
    return normalize({pieceSdf(b, p, q + Vector3{h, 0, 0}) - pieceSdf(b, p, q - Vector3{h, 0, 0}),
                      pieceSdf(b, p, q + Vector3{0, h, 0}) - pieceSdf(b, p, q - Vector3{0, h, 0}),
                      pieceSdf(b, p, q + Vector3{0, 0, h}) - pieceSdf(b, p, q - Vector3{0, 0, h})});
}
float traceFlesh(const BodyDef& b, const Piece& p, const PieceInj& in, Vector3 a, Vector3 z, float skin) {
    Vector3 d = z - a;
    float t0 = 0, t1 = 1;
    const float *A = &a.x, *D = &d.x, *L = &in.lo.x, *H = &in.hi.x;
    for (int k = 0; k < 3; k++) {
        float lo = L[k] - skin, hi = H[k] + skin;
        if (fabsf(D[k]) < 1e-7f) { if (A[k] < lo || A[k] > hi) return 2; continue; }
        float u = (lo - A[k]) / D[k], v = (hi - A[k]) / D[k];
        if (u > v) std::swap(u, v);
        t0 = std::max(t0, u); t1 = std::min(t1, v);
        if (t0 > t1) return 2;
    }
    float len = std::max(length(d), 1e-5f), t = t0;
    for (int k = 0; k < 40 && t <= t1; k++) {
        float s = pieceSdf(b, p, a + d * t) - skin;
        if (s < 0) return t;
        t += std::max(s * .7f, .003f) / len;
    }
    return 2;
}
Vector3 organCentre(const BodyDef& b, PartId part, Mat m) {
    struct Table {
        Vector3 brain{}, heart{};
        Table() {
            BodyDef ref;
            auto scan = [&](PartId p, Mat want) {
                Vector3 h = partInfo(ref, p).half * 1.3f, sum{}; float n = 0;
                for (float x = -h.x; x <= h.x; x += .01f) for (float y = -h.y; y <= h.y; y += .01f) for (float z = -h.z; z <= h.z; z += .01f)
                    if (tissueAt(ref, p, {x, y, z}) == want) sum += Vector3{x, y, z}, n++;
                return n > 0 ? sum * (1 / n) : Vector3{};
            };
            brain = scan(P_HEAD, M_BRAIN); heart = scan(P_CHEST, M_HEART);
        }
    };
    static const Table t;
    Vector3 r = part == P_HEAD && m == M_BRAIN ? t.brain : part == P_CHEST && m == M_HEART ? t.heart : Vector3{};
    return r * (partInfo(b, part).half / partInfo(part).half);
}

// ------------------------------------------------------------------------------- cut sites
CutSite* findSite(PieceInj& in, uint32_t id) {
    for (auto& s : in.sites) if (s.id == id) return &s;
    return nullptr;
}
CutSite* makeSite(CombatState& c, const BodyDef& b, const Piece& p, PieceInj& in, Vector3 at, Vector3 edge, Vector3 travel) {
    Vector3 v = normalize(travel - edge * dot(travel, edge));
    Vector3 n = normalize(cross(edge, v)), u = cross(v, n);
    for (auto& s : in.sites)
        if (fabsf(dot(s.n, n)) > .93f && fabsf(dot(at - s.o, s.n)) < .022f) { s.used = c.clock; return &s; }
    if (c.budget <= 0) return nullptr;
    c.budget--;
    // project the box, then find the occupied window with a coarse raster
    float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
    for (int k = 0; k < 8; k++) {
        Vector3 q = Vector3{k & 1 ? in.hi.x : in.lo.x, k & 2 ? in.hi.y : in.lo.y, k & 4 ? in.hi.z : in.lo.z} - at;
        float a[2] = {dot(q, u), dot(q, v)};
        for (int j = 0; j < 2; j++) lo[j] = std::min(lo[j], a[j]), hi[j] = std::max(hi[j], a[j]);
    }
    const int C = 14;
    float su = (hi[0] - lo[0]) / C, sv = (hi[1] - lo[1]) / C, reach = .55f * sqrtf(su * su + sv * sv);
    int cu0 = C, cu1 = -1, cv0 = C, cv1 = -1;
    for (int j = 0; j < C; j++) for (int i = 0; i < C; i++) {
        Vector3 q = at + u * (lo[0] + (i + .5f) * su) + v * (lo[1] + (j + .5f) * sv);
        if (q.x < in.lo.x - reach || q.y < in.lo.y - reach || q.z < in.lo.z - reach || q.x > in.hi.x + reach || q.y > in.hi.y + reach || q.z > in.hi.z + reach) continue;
        if (pieceSdf(b, p, q) < reach * .6f) cu0 = std::min(cu0, i), cu1 = std::max(cu1, i), cv0 = std::min(cv0, j), cv1 = std::max(cv1, j);
    }
    if (cu1 < cu0) return nullptr;
    CutSite s;
    s.o = at; s.u = u; s.v = v; s.n = n; s.used = c.clock; s.id = c.rng.next() | 1u;
    float w = (cu1 - cu0 + 1) * su, h = (cv1 - cv0 + 1) * sv;
    s.u0 = lo[0] + cu0 * su; s.v0 = lo[1] + cv0 * sv;
    s.cell = std::clamp(std::max(w, h) / 28, .0034f, .02f);
    s.nu = std::min(40, (int)ceilf(w / s.cell)); s.nv = std::min(40, (int)ceilf(h / s.cell));
    s.mat.assign((size_t)s.nu * s.nv, M_NONE); s.cut.assign(s.mat.size(), 0);
    float cm2 = s.cell * s.cell * 1e4f;
    for (int j = 0; j < s.nv; j++) for (int i = 0; i < s.nu; i++) {
        Vector3 q = at + u * (s.u0 + (i + .5f) * s.cell) + v * (s.v0 + (j + .5f) * s.cell);
        bool gone = false;
        for (auto& k : p.cuts) gone |= dot(q, k.n) > k.d;
        Mat m = gone ? M_NONE : tissueAt(b, p.part, q);
        if (m == M_NONE) continue;
        s.mat[j * s.nu + i] = m; s.total[m] += cm2; s.sumAll += cm2;
    }
    if (s.sumAll <= 0) return nullptr;
    if (in.sites.size() >= 5) {
        auto old = std::min_element(in.sites.begin(), in.sites.end(), [](auto& x, auto& y) { return x.used < y.used; });
        in.sites.erase(old);
    }
    in.sites.push_back(std::move(s));
    return &in.sites.back();
}
SweepResult sweepSite(CutSite& s, Vector3 a0, Vector3 b0, Vector3 a1, Vector3 b1, float tMax, float energy, float costMul, std::vector<int>* cells) {
    SweepResult r;
    struct Hit { float t, along; int i; };
    static thread_local std::vector<Hit> hits;
    hits.clear();
    auto uv = [&](Vector3 q) { q = q - s.o; return Vector2{dot(q, s.u) - s.u0, dot(q, s.v) - s.v0}; };
    Vector2 A0 = uv(a0), B0 = uv(b0), A1 = uv(a1), B1 = uv(b1);
    float move = std::max(hypotf(A1.x - A0.x, A1.y - A0.y), hypotf(B1.x - B0.x, B1.y - B0.y));
    int K = std::clamp((int)ceilf(move / .03f), 1, 10);
    for (int k = 0; k < K; k++) {
        float t0 = (float)k / K, t1 = (float)(k + 1) / K;
        if (t0 > tMax) break;
        Vector2 p0 = Vector2Lerp(A0, A1, t0), q0 = Vector2Lerp(B0, B1, t0), p1 = Vector2Lerp(A0, A1, t1), q1 = Vector2Lerp(B0, B1, t1);
        int i0 = std::max(0, (int)floorf(std::min({p0.x, q0.x, p1.x, q1.x}) / s.cell - .5f)), i1 = std::min(s.nu - 1, (int)ceilf(std::max({p0.x, q0.x, p1.x, q1.x}) / s.cell));
        int j0 = std::max(0, (int)floorf(std::min({p0.y, q0.y, p1.y, q1.y}) / s.cell - .5f)), j1 = std::min(s.nv - 1, (int)ceilf(std::max({p0.y, q0.y, p1.y, q1.y}) / s.cell));
        Vector2 e0 = q0 - p0, e1 = q1 - p1;
        float l0 = std::max(1e-6f, hypotf(e0.x, e0.y)), l1 = std::max(1e-6f, hypotf(e1.x, e1.y));
        for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) {
            int id = j * s.nu + i;
            if (!s.mat[id] || s.cut[id]) continue;
            Vector2 g{(i + .5f) * s.cell, (j + .5f) * s.cell};
            float d0 = (e0.x * (g.y - p0.y) - e0.y * (g.x - p0.x)) / l0, d1 = (e1.x * (g.y - p1.y) - e1.y * (g.x - p1.x)) / l1;
            if ((d0 > 0) == (d1 > 0) && d0 != 0) continue;
            float f = d0 == d1 ? 0 : d0 / (d0 - d1), t = t0 + (t1 - t0) * f;
            if (t > tMax) continue;
            Vector2 p = Vector2Lerp(p0, p1, f), e = Vector2Lerp(q0, q1, f) - p;
            float along = ((g.x - p.x) * e.x + (g.y - p.y) * e.y) / std::max(1e-9f, e.x * e.x + e.y * e.y), over = .5f * s.cell / l0;
            if (along < -over || along > 1 + over) continue;
            hits.push_back({t, saturate(along), id});
        }
    }
    std::sort(hits.begin(), hits.end(), [](const Hit& x, const Hit& y) { return x.t != y.t ? x.t < y.t : x.i < y.i; });
    float cm2 = s.cell * s.cell * 1e4f, on[MAT_COUNT]{};
    Vector3 sum{};
    for (auto& h : hits) {
        Mat m = (Mat)s.mat[h.i];
        float e = tissueCost(m) * cm2 * costMul;
        if (r.work + e > energy) { r.stopped = true; r.tStop = h.t; r.work = energy; break; }
        r.work += e;
        s.cut[h.i] = 1; s.done[m] += cm2; s.sumCut += cm2;
        r.cm2[m] += cm2; r.area += cm2;
        Vector3 a = lerp(a0, a1, h.t), b = lerp(b0, b1, h.t), at = lerp(a, b, h.along);
        Vector3 n = cross(b - a, lerp(a1 - a0, b1 - b0, h.along));
        if (dot(n, s.n) < 0) n = Vector3Negate(n);
        s.sumN += normalize(n, s.n) * cm2; s.sumC += at * cm2; s.sumW += cm2;
        sum += at; r.organ[m] += at; on[m]++;
        if (m == M_BONE && !r.bone) r.bone = true, r.firstBone = at;
        if (cells) cells->push_back(h.i);
    }
    float n = 0;
    for (int m = 0; m < MAT_COUNT; m++) { n += on[m]; if (on[m] > 0) r.organ[m] = r.organ[m] * (1 / on[m]); }
    if (n > 0) r.centre = sum * (1 / n);
    return r;
}
Wound gashOf(const CutSite& s, const std::vector<int>* cells, Vector3 edge, Vector3 dir) {
    float s0 = 1e9f, s1 = -1e9f, d0 = 1e9f, d1 = -1e9f;
    auto add = [&](int i) {
        Vector3 q = s.u * (s.u0 + (i % s.nu + .5f) * s.cell) + s.v * (s.v0 + (i / s.nu + .5f) * s.cell);
        float a = dot(q, edge), b = dot(q, dir);
        s0 = std::min(s0, a); s1 = std::max(s1, a); d0 = std::min(d0, b); d1 = std::max(d1, b);
    };
    if (cells) for (int i : *cells) add(i);
    else for (size_t i = 0; i < s.cut.size(); i++) if (s.cut[i]) add((int)i);
    float half = s.cell * .5f;
    Wound x; x.kind = Wound::GASH; x.dir = dir; x.edge = edge;
    x.depth = d1 - d0 + 2 * half; x.halfLen = (s1 - s0) * .5f + half;
    x.width = std::clamp(.003f + x.depth * .14f, .004f, .02f);
    x.tip = s.o + edge * ((s0 + s1) * .5f) + dir * (d1 + half);
    Vector3 n = normalize(cross(edge, dir));
    if (s.sumW > 0) x.tip += n * dot(s.sumC * (1 / s.sumW) - x.tip, n);
    return x;
}
bool siteReady(const CutSite& s, PartId part, bool finished) {
    float all = s.sumAll, f = s.sumCut / std::max(all, 1e-6f), ba = s.boneAll(), bf = ba > .05f ? s.boneCut() / ba : 1;
    if (f > .94f && bf > .9f) return true;
    if (!finished) return false;
    return f > (isLimb(part) ? .64f : .72f) && bf > (isLimb(part) ? .72f : .8f);
}

// ------------------------------------------------------------------------------- splitting
uint32_t splitNear(SimWorld& w, uint32_t id, Vector3 n, float d) {
    Piece* p = w.st.piece(id);
    if (!p || !p->flesh) return 0;
    float side = dot(p->flesh->centroid(), n) > d ? 1.f : -1.f;
    for (int k = 0; k < 6; k++)
        if (uint32_t r = w.splitPiece(id, n, d + side * k * .008f)) return r;
    return 0;
}
void spill(CombatState& c, SimWorld& w, uint32_t id, Mat organ, Vector3 lp, Vector3 dir) {
    Piece* p = w.st.piece(id);
    if (!p) return;
    PieceInj& in = c.inj[id];
    if (in.spilled & (1u << organ)) return;
    in.spilled |= 1u << organ;
    w.emit({EV_ORGAN_SPILL, organ, (int16_t)organ, id, 0, p->x.apply(lp), dir, {}, 1});
}
uint32_t sever(CombatState& c, SimWorld& w, uint32_t id, CutSite s, Vector3 vel, bool brutal) {
    Piece* p = w.st.piece(id);
    if (!p) return 0;
    Vector3 n = s.sumW > 0 ? normalize(s.sumN, s.n) : s.n, o = s.sumW > 0 ? s.sumC * (1 / s.sumW) : s.o;
    uint32_t nid = splitNear(w, id, n, dot(n, o));
    if (!nid) return 0;
    p = w.st.piece(id);
    Piece* q = w.st.piece(nid);
    PieceInj was = std::move(c.inj[id]);
    was.sites.clear(); was.bounds = false;
    c.inj[id] = was; c.inj[nid] = was;
    for (uint32_t k : {id, nid}) {
        Piece* x = w.st.piece(k); PieceInj& in = c.inj[k];
        const CutPlane face = x->cuts.back();
        // the open cross-section replaces the gashes that led to it; drop those now on the other half too
        size_t before = x->wounds.size();
        std::erase_if(x->wounds, [&](const Wound& wd) {
            float h = dot(wd.tip, face.n) - face.d;
            return h > wd.depth + wd.halfLen || (wd.kind == Wound::GASH && fabsf(h) < .03f && fabsf(dot(cross(wd.dir, wd.edge), face.n)) > .8f);
        });
        if (x->wounds.size() != before) x->woundRev++;
        in.open = 0; in.arrows = 0;
        in.artery = x->attached ? 1.f : .25f;
        in.muscle = std::max(0.f, in.muscle - .2f);
        if (!x->attached) in.internal = 0;
        for (PartId part : {P_HEAD, P_CHEST}) if (x->part == part) {
            Vector3 oc = organCentre(bodyOf(w, *x), part, part == P_HEAD ? M_BRAIN : M_HEART);
            if (length(oc) == 0 || dot(oc, face.n) <= face.d + .01f) continue;
            (part == P_HEAD ? in.brain : in.heart) = 1;
            if (part == P_HEAD && x->attached) c.act[x->actor].cause = DC_DECAP;     // only a neck stump is left
        }
        if (s.total[M_SPINE] > .1f && s.done[M_SPINE] / s.total[M_SPINE] > .5f) in.spine = 1;
    }
    // innards on the cut face
    Vector3 cen[MAT_COUNT]{}; float cnt[MAT_COUNT]{};
    for (int j = 0; j < s.nv; j++) for (int i = 0; i < s.nu; i++) {
        int m = s.mat[j * s.nu + i];
        if (isSpillable(m)) cen[m] += s.o + s.u * (s.u0 + (i + .5f) * s.cell) + s.v * (s.v0 + (j + .5f) * s.cell), cnt[m]++;
    }
    float cm2 = s.cell * s.cell * 1e4f;
    p = w.st.piece(id); q = w.st.piece(nid);
    Vector3 out = q->x.dir(q->cuts.back().n);
    for (int m = 0; m < MAT_COUNT; m++) if (cnt[m] * cm2 > 1.5f) {
        spill(c, w, id, (Mat)m, cen[m] * (1 / cnt[m]), normalize(Vector3Negate(out) + normalize(vel) * .5f));
        c.inj[nid].spilled |= 1u << m;
    }
    if (brutal) w.impulse(nid, q->x.pos, normalize(vel) * (injOf(c, *q).mass * std::min(3.5f, .25f * length(vel))));
    // tracks of other blades in this piece refer to rasters that no longer exist
    for (auto& t : c.tracks) if (t.piece == id && t.mode == Track::CUT) t.mode = Track::GHOST, t.t = 0;
    return nid;
}
void shatterFrozen(CombatState& c, SimWorld& w, uint32_t id, Vector3 lp) {
    std::vector<uint32_t> bits{id};
    int planes = 2 + c.rng.i(2);
    Piece* p = w.st.piece(id);
    if (!p) return;
    Vector3 vel = p->vel;
    for (int k = 0; k < planes; k++) {
        CutSite s; s.n = c.rng.unit();
        if (k == 0 && isLimb(p->part)) s.n = normalize(Vector3{s.n.x * .4f, 1, s.n.z * .4f});   // the first break always goes across a limb
        s.o = lp + c.rng.unit() * (.03f * k);
        size_t n = bits.size();
        for (size_t j = 0; j < n && bits.size() < 6; j++) if (uint32_t r = sever(c, w, bits[j], s, vel, false)) bits.push_back(r);
    }
    for (auto b : bits) if (Piece* q = w.st.piece(b)) {
        c.inj[b].artery *= .3f;   // frozen shut
        if (!q->attached) w.impulse(b, q->x.pos, c.rng.unit() * injOf(c, *q).mass);
    }
}

// ------------------------------------------------------------------------------- consequences
void requestSlowmo(CombatState& c) { if (c.slowCd <= 0) c.slow = .35f, c.slowCd = 2.5f; }
void credit(SimWorld& w, uint16_t victim, uint16_t attacker) {
    if (attacker && attacker != victim) if (auto* s = w.actorSim(victim)) s->lastHitBy = attacker;
}
void bodyImpulse(SimWorld& w, uint32_t id, Vector3 pos, Vector3 imp) {
    const Piece* p = w.st.piece(id);
    if (!p) return;
    float l = length(imp), cap = p->attached ? 28.f : injOf(combatOf(w), *p).mass * 5;   // crumbs must not become bullets
    if (l > cap) imp = imp * (cap / l);
    if (l > .01f) w.impulse(id, pos, imp);
}
void hurtActor(CombatState& c, SimWorld& w, uint16_t victim, float shock, float pain) {
    Actor* a = w.st.actor(victim);
    if (!a || !a->alive) return;
    ActorInj& s = c.act[victim];
    s.shock += shock / toughness(*a);
    a->pain = saturate(a->pain + pain);
    if (s.painCd <= 0 && pain > .05f) { s.painCd = .45f; w.emit({EV_PAIN, M_NONE, 0, victim, 0, a->pos + Vector3{0, 1.6f, 0}, {}, {}, saturate(pain * 1.6f)}); }
}
void stagger(CombatState& c, SimWorld& w, uint16_t actor, PartId part, float energy, float mul) {
    Actor* a = w.st.actor(actor);
    if (!a || !a->alive) return;
    float cap = a->player >= 0 ? 2.2f : std::max(.2f, enemyDef(a->body.kind).poise);
    a->poise -= energy / 170 * mul * (isLeg(part) ? 1.4f : 1.f) / cap;
    float s = saturate(energy / (90 * toughness(*a)));
    w.weaken(actor, part, 1 - .85f * s);
    for (int k = 0; k < PART_COUNT; k++)
        if (partInfo((PartId)k).parent == part || partInfo(part).parent == k) w.weaken(actor, (PartId)k, 1 - .55f * s);
    if (a->poise <= 0) {
        a->poise = .55f;
        w.knockdown(actor, a->player >= 0 ? .7f : 1.1f + .9f * c.rng.f());
    }
}
void putWound(SimWorld& w, uint32_t id, const Wound& now, const Wound* before) {
    Piece* p = w.st.piece(id);
    if (!p) return;
    if (before) for (auto& x : p->wounds)
        if (x.kind == before->kind && length(x.tip - before->tip) < 1e-5f && fabsf(x.depth - before->depth) < 1e-5f) { x = now; p->woundRev++; return; }
    if (now.kind == Wound::CRUSH || now.kind == Wound::BURN)
        for (auto& x : p->wounds) if (x.kind == now.kind && length(x.tip - now.tip) < (x.halfLen + now.halfLen) * .5f) {
            x.halfLen = std::min(.11f, std::max(x.halfLen, now.halfLen) * 1.08f); x.depth = std::min(.06f, x.depth + now.depth * .5f); p->woundRev++; return;
        }
    w.addWound(id, now);
}
void hurtTissue(CombatState& c, SimWorld& w, uint32_t id, const CutSite* s, const float cm2[MAT_COUNT], float depth) {
    Piece* p = w.st.piece(id);
    if (!p) return;
    PieceInj& in = c.inj[id];
    const BodyDef& b = bodyOf(w, *p);
    Vector3 h = partInfo(b, p->part).half;
    float ref = PI * h.x * h.z * 1e4f;    // cross-section of the part
    bool wasBroken = in.bone >= 1;
    if (s) {
        if (s->total[M_MUSCLE] > 0) in.muscle = std::max(in.muscle, s->done[M_MUSCLE] / s->total[M_MUSCLE]);
        float ba = s->boneAll();
        if (ba > .05f) { float f = s->boneCut() / ba; in.bone = std::max(in.bone, f > .7f && isLimb(p->part) ? 1.f : f * .7f); }
        if (s->total[M_SPINE] > .05f && cm2[M_SPINE] > 0) in.spine = std::max(in.spine, s->done[M_SPINE] / s->total[M_SPINE]);
        // fine vessels slip between raster cells: a limb cut most of the way through has lost its artery
        if (isLimb(p->part)) in.artery = std::max(in.artery, saturate((s->sumCut / s->sumAll - .45f) * 2.2f));
    } else {
        in.muscle = std::min(1.f, in.muscle + cm2[M_MUSCLE] / ref * .45f);
        in.bone = std::min(1.f, in.bone + cm2[M_BONE] / ref * 1.2f);
        in.spine = std::min(1.f, in.spine + cm2[M_SPINE] / 2.2f * frail(w, *p));
    }
    if (in.bone >= 1 && !wasBroken) w.emit({EV_BONE_BREAK, M_BONE, (int16_t)p->part, id, 0, p->x.pos, {}, {}, 1});
    in.artery = std::min(1.f, in.artery + cm2[M_ARTERY] / .45f);
    float sc = 1 / (b.bulk * b.bulk), vital = frail(w, *p);
    in.heart = std::min(1.f, in.heart + cm2[M_HEART] / 22 * sc * vital);
    in.lung = std::min(1.f, in.lung + cm2[M_LUNG] / 260 * sc);
    in.brain = std::min(1.f, in.brain + cm2[M_BRAIN] / 45 * sc * vital);
    float gutty = cm2[M_LIVER] + cm2[M_KIDNEY] + cm2[M_STOMACH] + cm2[M_GUT];
    in.organ = std::min(1.f, in.organ + gutty / 280 * sc);
    in.open += cm2[M_SKIN] * .0002f + cm2[M_MUSCLE] * .00033f + cm2[M_LIVER] * .0016f + cm2[M_KIDNEY] * .003f + cm2[M_HEART] * .012f
             + cm2[M_LUNG] * .0006f + (cm2[M_GUT] + cm2[M_STOMACH]) * .0003f + cm2[M_BRAIN] * .001f + cm2[M_BONE] * .0004f;
    in.open = std::min(in.open, .3f);
    p->bloody = std::min(1.f, p->bloody + depth * 1.5f + .04f);
    float work = 0;
    for (int m = 0; m < MAT_COUNT; m++) work += cm2[m] * tissueCost((Mat)m);
    float shock = work / 520 + (cm2[M_LUNG] + gutty) * sc / 900 + cm2[M_ARTERY] * .04f;
    if (p->part == P_HEAD) shock *= 1.7f;
    if (p->attached) hurtActor(c, w, p->actor, shock, work / 90);
}

// ------------------------------------------------------------------------------- armour
ArmorHit strikeArmor(CombatState& c, SimWorld& w, uint32_t id, Vector3 lp, Vector3 ld, StrikeKind k, float energy, float span, float sharp, float radius, uint32_t weapon) {
    ArmorHit r; r.passed = energy;
    Piece* p = w.st.piece(id);
    if (!p || !p->armor || !p->armorMesh) return r;
    const BodyDef& b = bodyOf(w, *p);
    Vector3 g = skinNormal(b, *p, lp);
    // the blow's own way in first (visors and gaps count), then straight above the spot
    float t = rayMesh(*p->armorMesh, lp - ld * .14f, ld);
    Vector3 dir = ld;
    // (a dented plate lies deeper than the skin used to)
    if (t > .2f) { dir = Vector3Negate(g); t = rayMesh(*p->armorMesh, lp + g * .08f, dir); if (t > .13f) return r; r.pos = lp + g * .08f + dir * t; }
    else r.pos = lp - ld * .14f + ld * t;
    r.covered = true;
    const ArmorDef& d = armorDef(p->armor);
    const Actor* a = w.st.actor(p->actor);
    ActorSim* as = w.actorSim(p->actor);
    ArmorMat m = armorMat(d.mat);
    float body = m.perMm * d.thickness * 1000 * d.hardness * (as && a && a->alive ? as->armorMul : 1.f);
    float worn = .35f + .65f * p->armorHp;
    Vector3 wp = p->x.apply(r.pos), wd = p->x.dir(ld);
    float square = std::max(.0f, -dot(ld, g));      // glancing blows skid off plate
    if (k == SK_BLUNT) {
        r.defeated = false;
        r.passed = energy * lerp(Vector3{1, 0, 0}, {m.bluntPass, 0, 0}, saturate(.4f + p->armorHp)).x;
        r.absorbed = energy - r.passed;
        p->armorHp -= energy * .9f / std::max(20.f, d.hp);
    } else {
        float need = body * worn * (k == SK_STAB ? m.stab : .55f + .45f * std::min(2.f, span / .08f)) / std::clamp(sharp, .35f, 2.f);
        if (matIsMetal(d.mat) && d.mat != M_MAIL) need *= 1.5f - .5f * square;
        r.defeated = energy > need;
        r.absorbed = r.defeated ? need : energy;
        r.passed = r.defeated ? energy - need : energy * m.cutPass;
        p->armorHp -= r.defeated ? .06f + need * .5f / std::max(20.f, d.hp) : energy * .3f / std::max(20.f, d.hp);
    }
    w.emit({EV_ARMOR_HIT, d.mat, (int16_t)p->armor, id, weapon, wp, wd, p->x.dir(g), energy});
    float deep = m.dent * energy / std::max(20.f, body) * (k == SK_BLUNT ? .06f : .014f);
    PieceInj& in = injOf(c, *p);
    float here = 0;                                                  // the body behind stops the plate from going further in
    for (auto& o : p->dents) here += o.depth * saturate(1 - length(o.pos - r.pos) / std::max(.02f, o.radius + .02f));
    deep = std::min({deep, std::max(.004f, .05f - .35f * in.dent), .034f - here});
    if (deep > .0025f) {
        float rad = k == SK_BLUNT ? radius * 1.25f + .025f : .035f;
        in.dent += deep;
        w.addDent(id, {r.pos, normalize(ld * .6f - g * .4f), rad, deep});
        w.emit({EV_ARMOR_DENT, d.mat, (int16_t)p->armor, id, weapon, wp, wd, p->x.dir(g), energy});
        in.meshRev = w.st.piece(id)->meshRev;
    }
    p = w.st.piece(id);
    if (p->armorHp <= 0) { p->armorHp = 0; in.dent = 0; w.shatterArmor(id); in.meshRev = p->meshRev; }
    return r;
}

// ------------------------------------------------------------------------------- blunt trauma
void bluntTrauma(CombatState& c, SimWorld& w, uint32_t id, Vector3 pos, Vector3 dir, float E, float radius, uint32_t weapon, bool showWound) {
    Piece* p = w.st.piece(id);
    if (!p || E < 1) return;
    Actor* a = w.st.actor(p->actor);
    const float tough = a ? toughness(*a) * a->body.bulk : 1;
    const PartId part = p->part;
    const uint16_t actor = p->actor;
    const bool attached = p->attached, alive = a && a->alive;
    PieceInj& in = injOf(c, *p);
    const BodyDef body = bodyOf(w, *p);
    Vector3 lp = p->x.inv(pos), ld = p->x.invDir(dir);
    if (a && (a->status & ST_FROZEN) && E > 28) { w.emit({EV_CRUSH, M_BONE, 0, id, weapon, pos, dir, Vector3Negate(dir), E}); shatterFrozen(c, w, id, lp); return; }
    for (int k = 0; k < 6; k++) { float s = pieceSdf(body, *p, lp); if (fabsf(s) < .002f) break; lp = lp - skinNormal(body, *p, lp) * s; }
    Vector3 g = skinNormal(body, *p, lp);
    float soft = E / tough;
    if (showWound && soft > 9) {
        Wound wd; wd.kind = Wound::CRUSH; wd.tip = lp; wd.dir = normalize(ld - g);
        wd.edge = normalize(cross(wd.dir, fabsf(wd.dir.y) < .9f ? Vector3{0, 1, 0} : Vector3{1, 0, 0}));
        wd.depth = std::min(.045f, soft * .00028f); wd.halfLen = std::clamp(radius * (.8f + soft / 260), .02f, .1f); wd.width = wd.halfLen;
        putWound(w, id, wd, nullptr);
    }
    p = w.st.piece(id);
    p->bloody = std::min(1.f, p->bloody + soft * .0012f);
    w.emit({EV_CRUSH, showWound ? M_MUSCLE : p->armor ? armorDef(p->armor).mat : M_SKIN, (int16_t)part, id, weapon, pos, dir, p->x.dir(g), E});

    float limit = BONE_LIMIT[part];
    bool broke = false;
    if (in.bone < 1) {
        in.bone += soft >= limit ? 1.f : .7f * (soft / limit) * (soft / limit);
        if (in.bone >= 1) { in.bone = 1; broke = true; w.emit({EV_BONE_BREAK, M_BONE, (int16_t)part, id, weapon, pos, dir, {}, E}); }
    }
    in.muscle = std::min(1.f, in.muscle + (isLimb(part) ? soft / 420 : soft / 1500));
    float shock = soft / 310;
    if (part == P_HEAD) {
        shock *= 1.5f;
        in.brain = std::min(1.f, in.brain + std::max(0.f, soft - 32) / 85 * frail(w, *p));
        if (alive && attached && soft > 34) applyStatus(w, actor, ST_STUN, .5f + soft / 80);
        if (alive && attached && soft > 55) w.knockdown(actor, 1.f + soft / 90);
        in.open += std::min(.03f, soft * .0002f);
    } else if (isLimb(part)) {
        shock *= .45f;
        in.internal += soft * .00004f;
        if (broke) in.internal += part == P_THIGH_L || part == P_THIGH_R ? .03f : .006f, shock += .06f;
    } else {
        in.internal += soft * .00011f;
        if (part == P_CHEST) { in.lung = std::min(1.f, in.lung + std::max(0.f, soft - 50) / 420); if (broke) in.internal += .02f, shock += .1f; }
        else in.organ = std::min(1.f, in.organ + std::max(0.f, soft - 40) / 350);
        in.spine = std::min(1.f, in.spine + std::max(0.f, soft - 190) / 160 * saturate(dot(ld, {0, 0, 1}) + .4f));   // from behind
    }
    if (attached) { hurtActor(c, w, actor, shock, soft / 110); stagger(c, w, actor, part, E, 1.5f); }

    // a skull that takes far more than it can hold bursts
    if (part == P_HEAD && (soft > 150 || (in.bone >= 1 && in.brain >= 1 && soft > 95)) && p->flesh && p->flesh->volume() > .0012f) {
        std::vector<uint32_t> bits{id};
        Vector3 oc = organCentre(body, P_HEAD, M_BRAIN), vel = dir * (4 + E * .02f);
        int planes = 2 + c.rng.i(3);
        for (int k = 0; k < planes; k++) {
            CutSite s; s.n = c.rng.unit(); s.n = normalize(s.n - ld * dot(s.n, ld) * .7f);   // cracks run away from the blow
            s.o = lerp(lp, oc, .55f) + c.rng.unit() * .02f;
            size_t n = bits.size();
            for (size_t j = 0; j < n && bits.size() < 7; j++) if (uint32_t r = sever(c, w, bits[j], s, vel, false)) bits.push_back(r);
        }
        for (auto x : bits) { c.inj[x].brain = 1; c.inj[x].spilled &= ~(1u << M_BRAIN); }
        for (size_t k = 0; k < std::min<size_t>(3, bits.size()); k++) if (Piece* q = w.st.piece(bits[k])) {
            spill(c, w, bits[k], M_BRAIN, q->x.inv(pos), normalize(dir + c.rng.unit() * .8f + Vector3{0, .5f, 0}));
            if (!q->attached) w.impulse(bits[k], q->x.pos, (dir * 2.5f + c.rng.unit() * 2 + Vector3{0, 1, 0}) * injOf(c, *q).mass);
        }
        if (alive) c.act[actor].cause = DC_CRUSH;
    }
}

// ------------------------------------------------------------------------------- stabs
StabResult stabTissue(CombatState& c, SimWorld& w, uint32_t id, Vector3 from, Vector3 dir, float maxLen, float width, float& energy, float costMul) {
    StabResult r;
    Piece* p = w.st.piece(id);
    if (!p) return r;
    const BodyDef& b = bodyOf(w, *p);
    const float step = .004f, cm2 = step * width * 1e4f;
    float area[MAT_COUNT]{}, artery = 0; int outside = 0;
    Vector3 organ[MAT_COUNT]{};
    Vector3 side = normalize(cross(dir, fabsf(dir.y) < .8f ? Vector3{0, 1, 0} : Vector3{1, 0, 0}));
    for (float s = step * .5f; s < maxLen; s += step) {
        Vector3 q = from + dir * s;
        if (pieceSdf(b, *p, q) >= 0) { if (++outside > 6) { r.exited = true; break; } continue; }
        outside = 0;
        Mat m = tissueAt(b, p->part, q);
        if (m == M_NONE) m = M_SKIN;
        float e = tissueCost(m) * cm2 * costMul;
        if (e > energy) { energy = 0; break; }
        energy -= e;
        r.depth = s + step * .5f;
        // the flanks of the blade reach further than its middle line
        for (float o : {-.3f, 0.f, .3f}) { Mat f = o == 0 ? m : tissueAt(b, p->part, q + side * (o * width)); if (f == M_ARTERY) artery += cm2 * .4f; else area[f] += cm2 / 3; }
        organ[m] = q;
        if (m == M_BONE && !r.bone) r.bone = true, r.bonePos = q;
    }
    area[M_ARTERY] = artery; area[M_NONE] = 0;
    if (r.depth > 0) hurtTissue(c, w, id, nullptr, area, r.depth);
    return r;
}

// ------------------------------------------------------------------------------- public entry points
static bool sparedByTeam(SimWorld& w, uint16_t attacker, uint16_t victim) {
    const Actor *a = w.st.actor(attacker), *v = w.st.actor(victim);
    return a && v && a != v && a->player >= 0 && v->player >= 0 && v->alive;
}
void hurtBlunt(SimWorld& w, uint32_t id, Vector3 pos, Vector3 dir, float E, float radius, uint16_t attacker, uint32_t status) {
    CombatState& c = combatOf(w);
    Piece* p = w.st.piece(id);
    if (!p || sparedByTeam(w, attacker, p->actor)) return;
    dir = normalize(dir);
    credit(w, p->actor, attacker);
    uint16_t actor = p->actor; bool attached = p->attached;
    bodyImpulse(w, id, pos, dir * std::min(25.f, sqrtf(std::max(0.f, E)) * 1.3f));
    ArmorHit h = strikeArmor(c, w, id, p->x.inv(pos), p->x.invDir(dir), SK_BLUNT, E, radius * 2, 0, radius, 0);
    bluntTrauma(c, w, id, pos, dir, h.passed, radius, 0, !h.covered || h.passed > 45);
    if (status && attached) applyStatus(w, actor, status);
}
float hurtStab(SimWorld& w, uint32_t id, Vector3 pos, Vector3 dir, float E, float width, uint16_t attacker, uint32_t status) {
    CombatState& c = combatOf(w);
    Piece* p = w.st.piece(id);
    if (!p || sparedByTeam(w, attacker, p->actor)) return 0;
    dir = normalize(dir);
    credit(w, p->actor, attacker);
    uint16_t actor = p->actor; bool attached = p->attached; PartId part = p->part;
    PieceInj& in = injOf(c, *p);
    Vector3 lp = p->x.inv(pos), ld = p->x.invDir(dir);
    float t = traceFlesh(bodyOf(w, *p), *p, in, lp, lp + ld * .5f, 0);
    if (t > 1) return 0;
    lp = lp + ld * (t * .5f);
    ArmorHit h = strikeArmor(c, w, id, lp, ld, SK_STAB, E, width, 1, width * .5f, 0);
    if (!h.defeated) { bluntTrauma(c, w, id, w.st.piece(id)->x.apply(lp), dir, h.passed, .03f, 0, false); return 0; }
    float e = h.passed, e0 = e;
    StabResult r = stabTissue(c, w, id, lp, ld, .5f, width, e, attached ? toughness(*w.st.actor(actor)) : 1);
    if (r.depth > .004f) {
        Wound wd; wd.kind = Wound::STAB; wd.tip = lp + ld * r.depth; wd.dir = ld; wd.depth = r.depth; wd.halfLen = width * .5f; wd.width = width * .3f;
        wd.edge = normalize(cross(ld, fabsf(ld.y) < .8f ? Vector3{0, 1, 0} : Vector3{1, 0, 0}));
        putWound(w, id, wd, nullptr);
    }
    w.emit({EV_STAB, M_SKIN, 0, id, 0, w.st.piece(id)->x.apply(lp), dir * 8, Vector3Negate(dir), e0 - e});
    stagger(c, w, actor, part, E * .6f, 1);
    if (status && attached) applyStatus(w, actor, status);
    return r.depth;
}
float hurtSlice(SimWorld& w, uint32_t id, Vector3 a0, Vector3 b0, Vector3 a1, Vector3 b1, float E, uint16_t attacker) {
    CombatState& c = combatOf(w);
    Piece* p = w.st.piece(id);
    if (!p || sparedByTeam(w, attacker, p->actor)) return 0;
    PieceInj& in = injOf(c, *p);
    const BodyDef& b = bodyOf(w, *p);
    Vector3 A0 = p->x.inv(a0), B0 = p->x.inv(b0), A1 = p->x.inv(a1), B1 = p->x.inv(b1), mv = (A1 + B1 - A0 - B0) * .5f;
    float best = 2, bs = 0;
    int n = std::clamp((int)(length(B0 - A0) / .02f), 4, 60);
    for (int k = 0; k <= n; k++) { float s = (float)k / n, t = traceFlesh(b, *p, in, lerp(A0, B0, s), lerp(A1, B1, s), 0); if (t < best) best = t, bs = s; }
    if (best > 1) return 0;
    Vector3 at = lerp(lerp(A0, B0, bs), lerp(A1, B1, bs), best);
    credit(w, p->actor, attacker);
    c.budget = std::max(c.budget, 1);
    size_t before = in.sites.size();
    CutSite* s = makeSite(c, b, *p, in, at, normalize(B0 - A0), mv);
    if (!s) return 0;
    float spent = 0;
    uint32_t sid = s->id;
    if (in.sites.size() != before || s->sumCut <= 0) {   // armour is met once per new cut
        ArmorHit h = strikeArmor(c, w, id, at, normalize(mv), SK_CUT, E, .08f, 1.5f, .03f, 0);
        if (!h.defeated) return E;
        spent = E - h.passed; E = h.passed;
        w.emit({EV_CUT, M_SKIN, 0, id, 0, w.st.piece(id)->x.apply(at), normalize(a1 - a0) * 12, normalize(cross(b0 - a0, a1 - a0)), E});
    }
    s = findSite(in, sid); p = w.st.piece(id);
    if (!s) return spent;
    const Actor* a = w.st.actor(p->actor);
    SweepResult r = sweepSite(*s, A0, B0, A1, B1, 1, E, a && a->alive && p->attached ? toughness(*a) : .8f, nullptr);
    if (r.area > 0) hurtTissue(c, w, id, s, r.cm2, .02f);
    if (r.bone) w.emit({EV_CUT, M_BONE, 0, id, 0, p->x.apply(r.firstBone), normalize(a1 - a0) * 12, p->x.dir(s->n), r.work});
    if (r.area > 0) { Wound g = gashOf(*s, nullptr, s->u, s->v); putWound(w, id, g, s->hasWound ? &s->wound : nullptr); s->wound = g; s->hasWound = true; }
    if (siteReady(*s, p->part, !r.stopped)) sever(c, w, id, *s, normalize(a1 - a0) * 8, true);
    return spent + r.work;
}
void hurtExplosion(SimWorld& w, Vector3 pos, float radius, float E, uint16_t attacker, uint32_t status) {
    CombatState& c = combatOf(w);
    struct T { uint32_t id; float d; };
    std::vector<T> hit;
    for (auto& p : w.st.pieces) {
        float d = std::max(0.f, length(p.x.pos - pos) - .12f);
        Vector3 wall;
        if (d < radius && !w.rayStatic(pos + Vector3{0, .1f, 0}, p.x.pos, &wall)) hit.push_back({p.id, d});
    }
    std::sort(hit.begin(), hit.end(), [](const T& a, const T& b) { return a.d < b.d; });
    std::vector<uint16_t> down;
    int torn = 0;
    for (auto& t : hit) {
        Piece* p = w.st.piece(t.id);
        if (!p) continue;
        float f = 1 - t.d / radius, e = E * f * f;
        Vector3 dir = normalize(p->x.pos - pos + Vector3{0, .25f, 0});
        uint16_t actor = p->actor; bool attached = p->attached;
        if (attached && std::find(down.begin(), down.end(), actor) == down.end()) { down.push_back(actor); w.knockdown(actor, .8f + 2 * f); if (status) applyStatus(w, actor, status); }
        const Actor* a = w.st.actor(actor);
        bool tear = torn < 4 && isLimb(p->part) && attached && e > 95 * (a ? toughness(*a) : 1) && !sparedByTeam(w, attacker, actor) && c.rng.chance(.6f);
        w.impulse(t.id, p->x.pos, dir * std::min(injOf(c, *p).mass * 7, sqrtf(e) * 1.1f));
        hurtBlunt(w, t.id, p->x.pos - dir * .06f, dir, e * .35f, .08f, attacker);
        if (tear && (p = w.st.piece(t.id))) {
            CutSite s; s.n = normalize(Vector3{0, 1, 0} + c.rng.unit() * .6f);
            s.o = injOf(c, *p).mid + s.n * c.rng.range(-.06f, .06f);
            credit(w, actor, attacker);
            if (sever(c, w, t.id, s, dir * 8, true)) torn++;
        }
    }
}
