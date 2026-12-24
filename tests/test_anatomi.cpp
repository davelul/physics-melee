// The body as a solid: field sanity, closed meshes that agree with the field, armour shells, dents, repeated cuts.
#include <array>
#include <chrono>
#include <cstdio>
#include <map>
#include "anatomy/anatomy.h"
#include "rogue/items.h"
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { if (fails++ < 40) { printf("FAIL line %d: %s  ", __LINE__, #c); printf(__VA_ARGS__); printf("\n"); } } } while (0)

// Every directed edge must be matched by its opposite once vertices are welded by position
static int openEdges(const CpuMesh& m) {
    std::map<std::array<float, 3>, int> id;
    auto key = [&](uint32_t k) { Vector3 p = m.v[k].p; return id.try_emplace({p.x, p.y, p.z}, (int)id.size()).first->second; };
    std::map<std::pair<int, int>, int> e;
    for (size_t t = 0; t + 2 < m.i.size(); t += 3) {
        int k[3] = {key(m.i[t]), key(m.i[t + 1]), key(m.i[t + 2])};
        for (int c = 0; c < 3; c++) { int a = k[c], b = k[(c + 1) % 3]; if (a < b) e[{a, b}]++; else if (b < a) e[{b, a}]--; }
    }
    int n = 0;
    for (auto& x : e) n += abs(x.second);
    return n;
}
static void checkMesh(const CpuMesh& m, const char* what, int a, int b, bool strict = true) {
    int open = openEdges(m);
    CHECK(!strict || open == 0, "%s %d %d: %d open edges", what, a, b, open);
    CHECK(m.volume() > 0, "%s %d %d: volume %g", what, a, b, m.volume());
    for (auto& v : m.v) {
        if (!(length(v.p) < 5) || fabsf(length(v.n) - 1) > .01f) { CHECK(false, "%s %d %d: bad vertex", what, a, b); break; }
    }
    for (size_t t = 0; t + 2 < m.i.size(); t += 3)
        if (m.v[m.i[t]].surf != m.v[m.i[t + 1]].surf || m.v[m.i[t]].surf != m.v[m.i[t + 2]].surf) { CHECK(false, "%s %d %d: mixed surf in a triangle", what, a, b); break; }
}
static Mat at(const BodyDef& b, PartId p, Vector3 bind) { return tissueAt(b, p, bind - partInfo(p).centre); }

int main() {
    // ---- the field on the reference-sized body
    BodyDef ref; ref.kind = AK_SWORDSMAN;
    const PartId trunk[] = {P_PELVIS, P_BELLY, P_CHEST, P_HEAD};
    int count[MAT_COUNT]{}, wrongOut = 0, wrongIn = 0;
    float asym = 0; int total = 0;
    for (float y = .83f; y < 1.82f; y += .007f) for (float z = -.14f; z < .16f; z += .007f) for (float x = -.2275f; x < .23f; x += .007f) for (PartId p : trunk) {
        Vector3 l = Vector3{x, y, z} - partInfo(p).centre;
        Mat m = tissueAt(ref, p, l); float d = partSdf(ref, p, l);
        count[m]++;
        wrongOut += d > 0 && m != M_NONE; wrongIn += d < -.0005f && m == M_NONE;
        if (p == P_HEAD || p == P_PELVIS) { total++; asym += m != tissueAt(ref, p, {-l.x, l.y, l.z}); }
    }
    CHECK(wrongOut == 0 && wrongIn == 0, "outside %d inside %d", wrongOut, wrongIn);
    for (int m = M_SKIN; m <= M_SPINE; m++) CHECK(count[m] > 5, "tissue %d only %d samples", m, count[m]);
    CHECK(count[M_LUNG] > count[M_HEART] * 4 && count[M_GUT] > count[M_STOMACH], "organ sizes");
    CHECK(asym / total < .01f, "head and pelvis are not symmetric: %g", asym / total);
    CHECK(at(ref, P_CHEST, {.02f, 1.335f, .03f}) == M_HEART, "heart missing");
    CHECK(at(ref, P_BELLY, {-.06f, 1.21f, .02f}) == M_LIVER && at(ref, P_BELLY, {.06f, 1.12f, 5}) == M_NONE, "liver");
    CHECK(at(ref, P_HEAD, {.03f, 1.73f, 0}) == M_BRAIN && at(ref, P_HEAD, {.031f, 1.682f, .076f}) == M_EYE, "brain/eye");
    // The cord runs unbroken from the pelvis to the skull
    for (float y = .93f; y < 1.63f; y += .002f) {
        PartId p = y < 1.06f ? P_PELVIS : y < 1.22f ? P_BELLY : y < 1.50f ? P_CHEST : P_HEAD;
        bool cord = false, bone = false;
        for (float z = -.13f; z < 0; z += .001f) { Mat m = at(ref, p, {0, y, z}); cord |= m == M_SPINE; bone |= m == M_BONE; }
        CHECK(cord && bone, "spine broken at y=%g", y);
    }
    // Bones and vessels run through the joints of the limbs, both sides alike
    for (float y = .14f; y < .92f; y += .01f) {
        PartId p = y > .5f ? P_THIGH_L : P_SHIN_L; int bone = 0, art = 0, diff = 0;
        for (float z = -.09f; z < .09f; z += .003f) for (float x = .02f; x < .18f; x += .003f) {
            Mat m = at(ref, p, {x, y, z}); bone += m == M_BONE || m == M_MARROW; art += m == M_ARTERY; diff += m != at(ref, (PartId)(p + 3), {-x, y, z});
        }
        CHECK(bone > 10 && art > 2 && diff == 0, "leg at y=%g: bone %d artery %d diff %d", y, bone, art, diff);
    }
    // Fat and grow only move the outside
    BodyDef fat; fat.kind = AK_BOSS_BUTCHER; fat.height = 2.35f; fat.bulk = 1.65f;
    Piece pc; pc.part = P_BELLY; pc.flesh = buildFlesh(fat, P_BELLY);
    auto sec = sampleSection(fat, pc, {0, 1, 0}, 0, .006f);
    float area = crossSectionArea(fat, pc, {0, 1, 0}, 0);
    CHECK(fabsf(sec.area - area) < area * .06f, "section area %g vs %g", sec.area, area);
    CHECK(sec.mat[M_FAT] > sec.area * .25f, "the butcher is not fat: %g", sec.mat[M_FAT] / sec.area);

    // ---- body meshes
    int maxTri = 0;
    for (int kind = 0; kind < AK_COUNT; kind++) for (uint32_t seed = 1; seed <= 3; seed++) {
        BodyDef b; b.kind = (ActorKind)kind; b.seed = seed * 77; b.height = 1.6f + .2f * seed + (kind == AK_BRUTE ? .4f : 0); b.bulk = kind == AK_BRUTE || kind == AK_BOSS_BUTCHER ? 1.6f : .85f + .1f * seed;
        for (int p = 0; p < PART_COUNT; p++) {
            auto m = buildFlesh(b, (PartId)p);
            checkMesh(*m, "flesh", kind, p);
            maxTri = std::max(maxTri, (int)m->i.size() / 3);
            float worst = 0; Vector3 w{};
            for (auto& v : m->v) if (float d = fabsf(partSdf(b, (PartId)p, v.p)); d > worst) worst = d, w = v.p;
            CHECK(worst < .011f, "mesh leaves the field by %g at %g %g %g (kind %d part %d)", worst, w.x, w.y, w.z, kind, p);
        }
    }
    CHECK(maxTri < 1500, "%d triangles", maxTri);

    // ---- armour in every material and look, whole, dented and cut
    Rng r(9);
    BodyDef b; b.kind = AK_KNIGHT;
    int shells = 0, openCuts = 0, cuts = 0; size_t grown = 0;
    for (Mat mat : {M_CLOTH, M_LEATHER, M_MAIL, M_STEEL, M_GOLD, M_BONE}) for (int look = 0; look < 18; look++) {
        ArmorDef d{}; d.id = 1; d.parts = 0xFFFF; d.mat = mat; d.thickness = .003f; d.look = (uint8_t)look;
        for (int p : {0, 1, 2, 3, 4, 5, 6, 10, 11, 12, 7}) {
            if (p == 7 && look) continue;
            auto m = buildArmor(b, (PartId)p, d);
            CHECK(m, "no armour for mat %d look %d part %d", mat, look, p);
            if (!m) continue;
            shells++;
            checkMesh(*m, "armour", mat * 100 + look, p);
            CHECK(m->i.size() / 3 < 7000, "%zu triangles in mat %d look %d part %d", m->i.size() / 3, mat, look, p);
            std::vector<Dent> dents;
            for (int k = 0; k < 5; k++) { const Vtx& v = m->v[r.i((int)m->v.size())]; dents.push_back({v.p, normalize(Vector3Negate(v.p)), r.range(.03f, .08f), r.range(.005f, .06f)}); }
            auto q = applyDents(*m, dents);
            checkMesh(*q, "dented", mat * 100 + look, p);
            for (int k = 0; k < 6; k++) q = applyDents(*q, {dents[k % 5]});
            grown = std::max(grown, q->v.size());
            Vector3 n = r.unit(); float o = dot(n, q->centroid());
            auto s = splitMesh(*q, n, o, SURF_METAL_CAP);
            if (s.split) { cuts++; openCuts += openEdges(s.below) + openEdges(s.above) > 0; float v = q->volume(); CHECK(fabsf(s.below.volume() + s.above.volume() - v) < v * .02f + 1e-7f, "armour volume lost: mat %d look %d part %d: %g of %g", mat, look, p, s.below.volume() + s.above.volume(), v); }
        }
    }
    CHECK(openCuts <= cuts / 50, "%d of %d armour cuts are open", openCuts, cuts);
    CHECK(grown < 24000, "%zu vertices after many dents", grown);

    // ---- a body hacked to pieces
    size_t worstV = 0; int leaks = 0, chops = 0;
    for (int k = 0; k < 300; k++) {
        CpuMesh m = *buildFlesh(b, (PartId)r.i(PART_COUNT));
        for (int c = 0; c < 10; c++) {
            Vector3 n = r.unit();
            auto s = splitMesh(m, n, dot(n, m.centroid()) + r.range(-.02f, .02f), SURF_CAP);
            if (!s.split) continue;
            chops++;
            float v = m.volume(), w = s.below.volume() + s.above.volume();
            CHECK(fabsf(v - w) < v * .01f + 1e-7f, "flesh volume %g -> %g", v, w);
            m = s.below.volume() > s.above.volume() ? s.below : s.above;
            leaks += openEdges(m) > 0;
            worstV = std::max(worstV, m.v.size());
        }
    }
    CHECK(leaks == 0, "%d of %d cut pieces are open", leaks, chops);
    CHECK(worstV < 2500, "%zu vertices after ten cuts", worstV);

    // ---- speed (printed, not judged: the build machine is shared)
    using Clock = std::chrono::steady_clock;
    auto ms = [](Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); };
    float sink = 0; auto t0 = Clock::now(); const int N = 400000;
    for (int k = 0; k < N; k++) { PartId p = (PartId)(k % PART_COUNT); Vector3 h = partInfo(p).half; sink += (float)tissueAt(b, p, Vector3{r.range(-1, 1), r.range(-1, 1), r.range(-1, 1)} * h); }
    double tis = ms(t0) / N * 1e6; t0 = Clock::now();
    for (int k = 0; k < 400; k++) sink += splitMesh(*buildFlesh(b, (PartId)(k % PART_COUNT)), r.unit(), 0, SURF_CAP).capArea;
    double spl = ms(t0) / 400; t0 = Clock::now();
    for (uint32_t s = 0; s < 10; s++) { BodyDef q; q.seed = 5005 + s; for (int p = 0; p < PART_COUNT; p++) sink += buildFlesh(q, (PartId)p)->v[0].p.x; }
    printf("tissueAt %.0f ns, split %.3f ms, new body %.1f ms, %d shells, worst head %d tris, %zu verts after 10 cuts, %zu after dents, open armour cuts %d/%d (%g)\n",
           tis, spl, ms(t0) / 10, shells, maxTri, worstV, grown, openCuts, cuts, sink * 0);
    printf(fails ? "%d failures\n" : "ok\n", fails);
    return fails != 0;
}
