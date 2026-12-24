// Body meshes, projected from the anatomy field: rays leave the part's axis and stop at the skin, so mesh and partSdf agree.
#include <functional>
#include <map>
#include <mutex>
#include <tuple>
#include <unordered_map>
#include "anatomy/body.h"
using field::vec3;

namespace {
struct Row { float y, phi; };   // phi 0 = around the shaft, else a ring on the rounded end at y

struct Lattice {
    int seg;
    float ax, az;               // section aspect, spreads the rays evenly over flat shapes
    float cx, cz;               // axis
    bool alongZ = false;        // foot: axis runs heel to toe
    float front = 0;            // >0 packs rays toward +Z (faces)
    std::vector<Row> rows;      // bottom to top, poles added automatically
    bool capLow, capHigh;       // the pole discs are inner surfaces (meat) where a neighbour is joined on
    float capPhi;
};

Lattice latticeFor(int limb) {
    const float d = DEG2RAD;
    auto L = [&](int seg, float ax, float az, float cx, float cz, float y0, float y1, float step, std::initializer_list<float> lo, std::initializer_list<float> hi, bool cl, bool ch, float cap) {
        Lattice l{seg, ax, az, cx, cz, false, 0, {}, cl, ch, cap * d};
        for (float p : lo) l.rows.push_back({y0, -p * d});
        int n = std::max(1, (int)roundf((y1 - y0) / step));
        for (int k = 0; k <= n; k++) l.rows.push_back({y0 + (y1 - y0) * k / n, 0});
        for (float p : hi) l.rows.push_back({y1, p * d});
        return l;
    };
    switch (limb) {
        case 0: return L(26, .16f, .10f, 0, 0, .90f, 1.06f, .027f, {66, 44, 22}, {28, 56}, false, true, 50);
        case 1: return L(26, .15f, .10f, 0, 0, 1.06f, 1.22f, .027f, {56, 28}, {28, 56}, true, true, 50);
        case 2: return L(28, .17f, .11f, 0, 0, 1.22f, 1.40f, .026f, {56, 28}, {11, 22, 34, 46, 59, 74}, true, false, 50);
        case 3: {
            Lattice l{30, .075f, .095f, 0, -.006f, false, .42f, {}, true, false, 50 * d};
            l.rows.push_back({1.50f, -52 * d}); l.rows.push_back({1.50f, -26 * d});
            for (float y : {1.50f, 1.528f, 1.547f, 1.559f, 1.574f, 1.590f, 1.602f, 1.613f, 1.628f, 1.643f, 1.655f, 1.667f, 1.678f, 1.689f, 1.700f, 1.712f}) l.rows.push_back({y, 0});
            for (float p : {13.f, 27.f, 42.f, 58.f, 74.f}) l.rows.push_back({1.712f, p * d});
            return l;
        }
        case 4: return L(15, 1, 1, .2075f, 0, 1.16f, 1.44f, .028f, {68, 36}, {22, 45, 68}, true, false, 66);
        case 5: return L(15, 1, 1, .215f, 0, .90f, 1.16f, .026f, {60, 32}, {36, 68}, true, true, 55);
        case 6: return L(18, 1, 1.25f, .2135f, .002f, .80f, .90f, .0165f, {72, 50, 30, 14}, {50}, false, true, 45);
        case 7: return L(18, 1, 1, .095f, 0, .50f, .93f, .031f, {68, 36}, {30, 60}, true, false, 66);
        case 8: return L(17, 1, 1, .095f, 0, .09f, .50f, .030f, {60, 32}, {36, 68}, true, true, 55);
        default: {
            Lattice l = L(16, 1.1f, 1, .0985f, .040f, -.035f, .108f, .022f, {66, 44, 22}, {22, 44, 66}, false, false, 90);
            l.alongZ = true;
            return l;
        }
    }
}
int limbIndex(int p) { return p < 4 ? p : p < 10 ? 4 + (p - 4) % 3 : 7 + (p - 10) % 3; }

// Everything the torso can shade itself with; limbs swing, so they only see themselves
float occluder(const BodyModel& m, int part, vec3 p) {
    field::vec2 l;
    float d = field::anat_solid(p, part, m.shape[part], l);
    if (part <= P_CHEST || part == P_HEAD) for (int k = P_PELVIS; k <= P_HEAD; k++) {
        if (k == part) continue;
        float y = p.y;
        if ((k == P_PELVIS && y > 1.2f) || (k == P_BELLY && (y < .95f || y > 1.33f)) || (k == P_CHEST && y < 1.12f) || (k == P_HEAD && y < 1.42f)) continue;
        d = std::min(d, field::anat_solid(p, k, m.shape[k], l));
    }
    return d;
}

std::shared_ptr<const CpuMesh> make(const BodyModel& m, PartId part) {
    const bool mirror = (part >= P_UARM_R && part <= P_HAND_R) || part >= P_THIGH_R;
    const int left = mirror ? part - 3 : part, limb = limbIndex(part);
    const auto& B = m.shape[part];
    Lattice L = latticeFor(limb);
    const bool dressed = B.o.x > 0;
    // A crisp hem where clothing starts and ends
    if (dressed && !L.alongZ) for (float e : {B.o.y, B.o.z}) {
        if (e < L.rows.front().y + .012f || e > L.rows.back().y - .012f) continue;
        std::erase_if(L.rows, [&](const Row& r) { return r.phi == 0 && fabsf(r.y - e) < .011f; });
        auto it = std::find_if(L.rows.begin(), L.rows.end(), [&](const Row& r) { return r.phi >= 0 && r.y > e; });
        it = L.rows.insert(it, {e + .0004f, 0});
        L.rows.insert(it, {e - .0004f, 0});
    }
    const bool belt = m.belt && part == P_PELVIS && dressed;
    if (belt) {
        std::erase_if(L.rows, [](const Row& r) { return r.phi == 0 && r.y > 1.0f && r.y < 1.059f; });
        auto it = std::find_if(L.rows.begin(), L.rows.end(), [](const Row& r) { return r.phi >= 0 && r.y > 1.0f; });
        L.rows.insert(it, {{1.010f, 0}, {1.0104f, 0}, {1.0496f, 0}, {1.050f, 0}});
    }
    auto beltAt = [&](float y) { return belt && y > 1.0102f && y < 1.0498f; };

    const int R = (int)L.rows.size(), N = L.seg;
    const uint32_t seed = m.def.seed * 131 + part * 17;
    const vec3 noiseOff((seed % 97) * 1.7f, (seed % 89) * 2.3f, (seed % 83) * 1.1f);
    std::vector<vec3> P;        // squeezed bind space
    P.reserve((R * N + 2));
    auto solid = [&](vec3 p) { field::vec2 l; return field::anat_solid(p, left, B, l); };
    auto shoot = [&](vec3 o, vec3 dir, float guess) {
        float a = 0, b = 0;
        if (guess > 0 && solid(o + dir * (guess * .85f)) < 0) a = guess * .85f;
        float d = solid(o + dir * a);
        b = a;
        for (int k = 0; k < 40 && d < 0; k++) { a = b; b += std::max(.0025f, -d * .8f); d = solid(o + dir * b); }
        float da = solid(o + dir * a), db = d;
        for (int k = 0; k < 6 && b - a > 1e-5f; k++) {
            float t = k & 1 ? (a + b) * .5f : a + (b - a) * std::clamp(da / (da - db), .02f, .98f);
            d = solid(o + dir * t);
            if (d < 0) a = t, da = d; else b = t, db = d;
        }
        return (a + b) * .5f;
    };
    auto rayFor = [&](const Row& r, float th, vec3& o, vec3& dir) {
        float c = cosf(r.phi), s = sinf(r.phi), u = cosf(th) * L.ax, v = sinf(th) * L.az, l = sqrtf(u * u + v * v);
        u *= c / l; v *= c / l;
        if (L.alongZ) { o = vec3(L.cx, L.cz, r.y); dir = vec3(u, -v, s); }
        else { o = vec3(L.cx, r.y, L.cz); dir = vec3(u, s, v); }
    };
    std::vector<float> guess(N, 0);
    auto wrinkle = [&](vec3 p) {
        float w = m.cloth[part];
        if (w <= 0 || p.y < B.o.y || p.y > B.o.z) return 0.f;
        float n = field::anat_noise(p * 16.0f + noiseOff) + .5f * field::anat_noise(vec3(p.x * 40, p.y * 22, p.z * 40) + noiseOff);
        return w * (n - .55f);
    };
    for (int r = 0; r < R; r++) for (int s = 0; s < N; s++) {
        float th = 2 * PI * s / N;
        th = PI * .5f + th;                                  // s = 0 faces +Z: a vertex column runs down the nose
        if (L.front > 0) th += L.front * sinf(th - PI * .5f) * -1.f;
        vec3 o, dir; rayFor(L.rows[r], th, o, dir);
        float t = shoot(o, dir, guess[s]);
        guess[s] = L.rows[r].phi == 0 ? t : 0;
        t += wrinkle(o + dir * t) + (beltAt(o.y) ? .0045f : 0);
        P.push_back(o + dir * t);
    }
    vec3 o, dir;
    for (int k = 0; k < 2; k++) {
        Row r = k ? L.rows.back() : L.rows.front();
        r.phi = k ? PI * .5f : -PI * .5f;
        rayFor(r, 0, o, dir);
        if (L.alongZ) dir = vec3(0, 0, k ? 1.f : -1.f); else dir = vec3(0, k ? 1.f : -1.f, 0);
        P.push_back(o + dir * shoot(o, dir, 0));
    }
    const uint32_t south = R * N, north = south + 1;

    // Height of hair or beard above the scalp at each lattice point
    std::vector<float> fur(part == P_HEAD ? P.size() : 0);
    for (size_t k = 0; k < fur.size(); k++) { field::vec2 l; field::anat_solid(P[k], part, B, l); fur[k] = l.y; }
    auto surfOf = [&](vec3 c, float phi, float hair) -> uint8_t {
        if ((phi < -L.capPhi && L.capLow) || (phi > L.capPhi && L.capHigh)) return SURF_CAP;
        if (part == P_CHEST && c.y > 1.492f && c.x * c.x + (c.z + .012f) * (c.z + .012f) < .036f * .036f) return SURF_CAP;
        if (part == P_HEAD) {
            if (hair > .0025f) return SURF_HAIR;
            return c.z > .012f && c.y > 1.553f ? SURF_FACE : SURF_SKIN;
        }
        if (beltAt(c.y)) return SURF_LEATHER;
        return dressed && c.y > B.o.y && c.y < B.o.z ? m.dress[part] : m.under[part];
    };

    auto mesh = std::make_shared<CpuMesh>();
    std::unordered_map<uint32_t, uint32_t> remap;   // lattice vertex + surf -> mesh vertex: no triangle mixes surfs
    const float w = 1 + B.s.w;
    std::vector<uint8_t> shade(P.size());
    // Normals on the lattice first, for occlusion
    std::vector<uint32_t> F; std::vector<uint8_t> fs;
    auto tri = [&](uint32_t a, uint32_t b, uint32_t c, uint8_t s) { F.insert(F.end(), {a, b, c}); fs.push_back(s); };
    auto at = [&](int r, int s) { return (uint32_t)(r * N + s % N); };
    auto furAt = [&](std::initializer_list<uint32_t> v) { float f = 0; if (!fur.empty()) for (auto k : v) f += fur[k] / v.size(); return f; };
    for (int s = 0; s < N; s++) {
        vec3 c = (P[south] + P[at(0, s)] + P[at(0, s + 1)]) * (1 / 3.f);
        tri(south, at(0, s), at(0, s + 1), surfOf(c, -PI * .5f, 0));
        for (int r = 0; r + 1 < R; r++) {
            uint32_t a = at(r, s), b = at(r, s + 1), d = at(r + 1, s), e = at(r + 1, s + 1);
            const vec3 mid = (P[a] + P[b] + P[d] + P[e]) * .25f;
            auto face = [&](uint32_t i, uint32_t j, uint32_t k) { tri(i, j, k, surfOf(mid, (L.rows[r].phi + L.rows[r + 1].phi) * .5f, furAt({i, j, k}))); };
            // split along the shorter diagonal
            if (length(P[a] - P[e]) <= length(P[b] - P[d])) { face(a, d, e); face(a, e, b); }
            else { face(a, d, b); face(b, d, e); }
        }
        c = (P[north] + P[at(R - 1, s)] + P[at(R - 1, s + 1)]) * (1 / 3.f);
        tri(north, at(R - 1, s + 1), at(R - 1, s), surfOf(c, PI * .5f, furAt({north, at(R - 1, s), at(R - 1, s + 1)})));
    }
    std::vector<vec3> Nn(P.size());
    for (size_t t = 0; t < F.size(); t += 3) {
        Vector3 a = P[F[t]].rl(), n = cross(P[F[t + 1]].rl() - a, P[F[t + 2]].rl() - a);
        // The ring where a joint's rounded end begins keeps the normal of the shaft, so neighbours meet without a seam
        auto ring = [&](uint32_t v) { return v < south ? L.rows[v / N].phi : v == south ? -1.f : 1.f; };
        float lo = std::min({ring(F[t]), ring(F[t + 1]), ring(F[t + 2])}), hi = std::max({ring(F[t]), ring(F[t + 1]), ring(F[t + 2])});
        bool end = (lo < 0 && L.capLow) || (hi > 0 && L.capHigh);
        for (int k = 0; k < 3; k++) if (!end || ring(F[t + k]) != 0) Nn[F[t + k]] = Nn[F[t + k]] + vec3(n);
    }
    for (size_t k = 0; k < P.size(); k++) {
        vec3 n(normalize(Nn[k].rl()));
        float ao = 0;
        for (float h : {.022f, .060f}) ao += field::clamp(occluder(m, left, P[k] + n * h) / h, 0, 1);
        ao *= .5f;
        float tint = 14 * (field::anat_noise(P[k] * 23.0f + noiseOff) - .5f) + 9000 * wrinkle(P[k]) * (m.cloth[part] > .002f ? 1.f : .6f);
        shade[k] = (uint8_t)std::clamp(52 + 84 * ao + tint, 10.f, 200.f);
    }
    for (size_t t = 0; t < F.size(); t += 3) {
        uint32_t id[3];
        for (int k = 0; k < 3; k++) {
            uint32_t l = F[t + k];
            auto [it, fresh] = remap.try_emplace(l * 16 + fs[t / 3], (uint32_t)mesh->v.size());
            if (fresh) {
                vec3 q = P[l];
                q.x = L.alongZ || limb >= 4 ? (limb == 6 ? .215f : limb == 9 ? .095f : q.x) : 0;   // squeeze axis
                vec3 b = P[l];
                if (B.s.w != 0) { b.x = q.x + (b.x - q.x) / w; b.z = b.z / w; }
                if (mirror) b.x = -b.x;
                Vector3 nn{Nn[l].x / m.scale.x * (mirror ? -1.f : 1.f), Nn[l].y / m.scale.y, Nn[l].z / m.scale.z};
                mesh->v.push_back({fromBind(m, part, b), normalize(nn), fs[t / 3], fs[t / 3] == SURF_CAP ? (uint8_t)128 : shade[l]});
            }
            id[k] = it->second;
        }
        if (mirror) std::swap(id[1], id[2]);
        mesh->i.insert(mesh->i.end(), {id[0], id[1], id[2]});
    }
    return mesh;
}
}  // namespace

std::shared_ptr<const CpuMesh> buildFlesh(const BodyDef& b, PartId part) {
    struct Entry { std::shared_ptr<const CpuMesh> m; uint64_t used; };
    static std::mutex mx;
    static std::map<std::tuple<int, uint32_t, float, float, int, int>, Entry> cache;
    static uint64_t clock = 0;
    const auto key = std::make_tuple((int)b.kind, b.seed, b.height, b.bulk, (int)b.palette, (int)part);
    {
        std::scoped_lock l(mx);
        if (auto it = cache.find(key); it != cache.end()) { it->second.used = ++clock; return it->second.m; }
    }
    auto m = make(bodyModel(b), part);
    std::scoped_lock l(mx);
    if (cache.size() > 80 * PART_COUNT) {   // long runs meet hundreds of enemies: forget the oldest half
        std::vector<uint64_t> u;
        for (auto& e : cache) u.push_back(e.second.used);
        std::nth_element(u.begin(), u.begin() + u.size() / 2, u.end());
        std::erase_if(cache, [lim = u[u.size() / 2]](auto& e) { return e.second.used < lim; });
    }
    return (cache[key] = {m, ++clock}).m;
}

void smoothNormals(CpuMesh& m, float creaseCos) {
    // Vertices on the same spot share a normal unless their surfaces meet at a sharp edge.
    std::vector<uint32_t> order(m.v.size());
    for (uint32_t k = 0; k < order.size(); k++) order[k] = k;
    auto less = [&](uint32_t a, uint32_t b) {
        const Vector3 &p = m.v[a].p, &q = m.v[b].p;
        return p.x != q.x ? p.x < q.x : p.y != q.y ? p.y < q.y : p.z < q.z;
    };
    std::sort(order.begin(), order.end(), less);
    std::vector<Vector3> n(m.v.size(), Vector3{});
    for (size_t t = 0; t + 2 < m.i.size(); t += 3) {
        Vector3 a = m.v[m.i[t]].p, c = cross(m.v[m.i[t + 1]].p - a, m.v[m.i[t + 2]].p - a);
        for (int k = 0; k < 3; k++) n[m.i[t + k]] += c;
    }
    for (size_t a = 0; a < order.size();) {
        size_t b = a + 1;
        while (b < order.size() && !less(order[a], order[b])) b++;
        for (size_t k = a; k < b; k++) {
            Vector3 own = normalize(n[order[k]]), s{};
            for (size_t j = a; j < b; j++) if (creaseCos <= -1 || dot(normalize(n[order[j]]), own) >= creaseCos) s += n[order[j]];
            m.v[order[k]].n = normalize(s, own);
        }
        a = b;
    }
}
