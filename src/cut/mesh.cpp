#include "cut/mesh.h"
#include <array>
#include <map>
#include <unordered_map>
#include "mapbox/earcut.hpp"

float CpuMesh::volume() const {
    float s = 0;
    for (size_t k = 0; k + 2 < i.size(); k += 3) s += dot(v[i[k]].p, cross(v[i[k + 1]].p, v[i[k + 2]].p));
    return s / 6;
}
Vector3 CpuMesh::centroid() const {
    Vector3 c{}; float s = 0;
    for (size_t k = 0; k + 2 < i.size(); k += 3) {
        Vector3 a = v[i[k]].p, b = v[i[k + 1]].p, d = v[i[k + 2]].p;
        float w = dot(a, cross(b, d));
        c += (a + b + d) * (w * 0.25f); s += w;
    }
    return fabsf(s) > 1e-12f ? c / s : c;
}
void CpuMesh::bounds(Vector3& lo, Vector3& hi) const {
    lo = {1e9f, 1e9f, 1e9f}; hi = {-1e9f, -1e9f, -1e9f};
    for (auto& q : v) { lo = Vector3Min(lo, q.p); hi = Vector3Max(hi, q.p); }
}
void CpuMesh::append(const CpuMesh& o, const Xform& x) {
    uint32_t base = (uint32_t)v.size();
    for (Vtx q : o.v) { q.p = x.apply(q.p); q.n = x.dir(q.n); v.push_back(q); }
    for (uint32_t k : o.i) i.push_back(base + k);
}
CpuMesh meshBox(Vector3 h, uint8_t surf) {
    CpuMesh m;
    const Vector3 N[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (auto n : N) {
        Vector3 u = fabsf(n.y) > 0.5f ? Vector3{1, 0, 0} : Vector3{0, 1, 0};
        Vector3 w = cross(n, u);
        uint32_t b = (uint32_t)m.v.size();
        for (auto [su, sw] : {std::pair{-1.f, -1.f}, {1.f, -1.f}, {1.f, 1.f}, {-1.f, 1.f}})
            m.v.push_back({(n + u * su + w * sw) * h, n, surf, 128});
        for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) m.i.push_back(b + k);
    }
    return m;
}
CpuMesh meshEllipsoid(Vector3 r, int seg, int rings, uint8_t surf) {
    CpuMesh m;
    auto add = [&](float th, float ph) {
        Vector3 d{sinf(th) * cosf(ph), cosf(th), sinf(th) * sinf(ph)};
        m.v.push_back({d * r, normalize(d / r), surf, 128});
    };
    add(0, 0);
    for (int a = 1; a < rings; a++) for (int s = 0; s < seg; s++) add(PI * a / rings, 2 * PI * s / seg);
    add(PI, 0);
    uint32_t last = (uint32_t)m.v.size() - 1;
    auto id = [&](int a, int s) { return (uint32_t)(1 + (a - 1) * seg + s % seg); };
    for (int s = 0; s < seg; s++) {
        for (uint32_t k : {0u, id(1, s + 1), id(1, s)}) m.i.push_back(k);
        for (int a = 1; a < rings - 1; a++)
            for (uint32_t k : {id(a, s), id(a, s + 1), id(a + 1, s + 1), id(a, s), id(a + 1, s + 1), id(a + 1, s)}) m.i.push_back(k);
        for (uint32_t k : {last, id(rings - 1, s), id(rings - 1, s + 1)}) m.i.push_back(k);
    }
    return m;
}

namespace {
struct Key { int64_t a, b, c; bool operator==(const Key&) const = default; };
struct KeyHash { size_t operator()(const Key& k) const { return (size_t)(k.a * 73856093 ^ k.b * 19349663 ^ k.c * 83492791); } };
Key keyOf(Vector3 p) { return {llroundf(p.x * 2e5f), llroundf(p.y * 2e5f), llroundf(p.z * 2e5f)}; }  // 5 micron weld
}  // namespace

SplitResult splitMesh(const CpuMesh& m, Vector3 n, float d, uint8_t capSurf) {
    SplitResult r;
    n = normalize(n);
    std::vector<float> sd(m.v.size());
    bool pos = false, neg = false;
    for (size_t k = 0; k < sd.size(); k++) {
        sd[k] = dot(m.v[k].p, n) - d;
        if (fabsf(sd[k]) < 2e-5f) sd[k] = -2e-5f;   // never exactly on the plane: every crossing is a clean edge crossing
        (sd[k] > 0 ? pos : neg) = true;
    }
    if (!pos || !neg) { (pos ? r.above : r.below) = m; return r; }
    r.split = true;

    std::vector<int> mapB(m.v.size(), -1), mapA(m.v.size(), -1);
    auto put = [&](CpuMesh& out, std::vector<int>& mp, uint32_t k) {
        if (mp[k] < 0) { mp[k] = (int)out.v.size(); out.v.push_back(m.v[k]); }
        return (uint32_t)mp[k];
    };
    // Boundary segments welded by position
    std::vector<Vector3> pts;
    std::unordered_map<Key, int, KeyHash> weld;
    auto weldPt = [&](Vector3 p) {
        auto [it, fresh] = weld.try_emplace(keyOf(p), (int)pts.size());
        if (fresh) pts.push_back(p);
        return it->second;
    };
    std::multimap<int, int> next;
    struct Cut { uint32_t b, a; Vector3 p; };
    std::map<std::pair<uint32_t, uint32_t>, Cut> cutCache;
    auto cutEdge = [&](uint32_t i0, uint32_t i1) -> Cut& {
        auto key = std::minmax(i0, i1);
        auto it = cutCache.find(key);
        if (it != cutCache.end()) return it->second;
        const Vtx &p = m.v[key.first], &q = m.v[key.second];
        float t = sd[key.first] / (sd[key.first] - sd[key.second]);
        Vtx c = p; c.p = lerp(p.p, q.p, t); c.n = normalize(lerp(p.n, q.n, t), p.n);
        c.shade = (uint8_t)(p.shade + (q.shade - p.shade) * t);
        Cut k{(uint32_t)r.below.v.size(), (uint32_t)r.above.v.size(), c.p};
        r.below.v.push_back(c); r.above.v.push_back(c);
        return cutCache[key] = k;
    };
    for (size_t t = 0; t + 2 < m.i.size(); t += 3) {
        uint32_t id[3] = {m.i[t], m.i[t + 1], m.i[t + 2]};
        int up = (sd[id[0]] > 0) + (sd[id[1]] > 0) + (sd[id[2]] > 0);
        if (up == 0) { for (auto k : id) r.below.i.push_back(put(r.below, mapB, k)); continue; }
        if (up == 3) { for (auto k : id) r.above.i.push_back(put(r.above, mapA, k)); continue; }
        bool lonelyUp = up == 1;
        int s = 0;
        while ((sd[id[s]] > 0) != lonelyUp) s++;
        uint32_t L = id[s], A = id[(s + 1) % 3], B = id[(s + 2) % 3];
        Cut c1 = cutEdge(L, A), c2 = cutEdge(B, L);
        CpuMesh& lone = lonelyUp ? r.above : r.below;
        CpuMesh& pair = lonelyUp ? r.below : r.above;
        auto &mL = lonelyUp ? mapA : mapB, &mP = lonelyUp ? mapB : mapA;
        uint32_t l1 = lonelyUp ? c1.a : c1.b, l2 = lonelyUp ? c2.a : c2.b, p1 = lonelyUp ? c1.b : c1.a, p2 = lonelyUp ? c2.b : c2.a;
        for (uint32_t k : {put(lone, mL, L), l1, l2}) lone.i.push_back(k);
        uint32_t pa = put(pair, mP, A), pb = put(pair, mP, B);
        for (uint32_t k : {pa, pb, p2, pa, p2, p1}) pair.i.push_back(k);
        // boundary direction so that the loop is CCW around +n as seen by the lower half's cap
        int w1 = weldPt(c1.p), w2 = weldPt(c2.p);
        if (w1 != w2) lonelyUp ? next.emplace(w1, w2) : next.emplace(w2, w1);
    }
    // Chain segments into loops
    Vector3 ux = normalize(fabsf(n.y) < 0.9f ? cross(Vector3{0, 1, 0}, n) : cross(Vector3{1, 0, 0}, n)), uy = cross(n, ux);
    using P2 = std::array<double, 2>;
    struct Loop { std::vector<int> id; std::vector<P2> p; double area = 0; };
    std::vector<Loop> loops;
    while (!next.empty()) {
        Loop l;
        auto it = next.begin();
        int start = it->first, cur = start;
        while (true) {
            auto f = next.find(cur);
            if (f == next.end()) break;
            l.id.push_back(cur);
            cur = f->second;
            next.erase(f);
            if (cur == start) break;
        }
        if (l.id.size() < 3) continue;
        for (int k : l.id) l.p.push_back({dot(pts[k], ux), dot(pts[k], uy)});
        for (size_t a = 0, b = l.p.size() - 1; a < l.p.size(); b = a++) l.area += (l.p[b][0] * l.p[a][1] - l.p[a][0] * l.p[b][1]) * 0.5;
        if (fabs(l.area) > 1e-9) loops.push_back(std::move(l));
    }
    auto inside = [](const Loop& l, P2 q) {
        bool in = false;
        for (size_t a = 0, b = l.p.size() - 1; a < l.p.size(); b = a++)
            if ((l.p[a][1] > q[1]) != (l.p[b][1] > q[1]) &&
                q[0] < (l.p[b][0] - l.p[a][0]) * (q[1] - l.p[a][1]) / (l.p[b][1] - l.p[a][1]) + l.p[a][0]) in = !in;
        return in;
    };
    // Even nesting depth = outline, odd = hole
    std::vector<int> depth(loops.size(), 0);
    for (size_t a = 0; a < loops.size(); a++)
        for (size_t b = 0; b < loops.size(); b++)
            if (a != b && fabs(loops[b].area) > fabs(loops[a].area) && inside(loops[b], loops[a].p[0])) depth[a]++;
    for (size_t a = 0; a < loops.size(); a++) {
        if (depth[a] & 1) continue;
        std::vector<std::vector<P2>> poly{loops[a].p};
        std::vector<int> ids = loops[a].id;
        for (size_t b = 0; b < loops.size(); b++)
            if (depth[b] == depth[a] + 1 && inside(loops[a], loops[b].p[0])) {
                poly.push_back(loops[b].p);
                ids.insert(ids.end(), loops[b].id.begin(), loops[b].id.end());
            }
        auto tri = mapbox::earcut<uint32_t>(poly);
        uint32_t bb = (uint32_t)r.below.v.size(), ba = (uint32_t)r.above.v.size();
        for (int k : ids) {
            r.below.v.push_back({pts[k], n, capSurf, 128});
            r.above.v.push_back({pts[k], Vector3Negate(n), capSurf, 128});
        }
        for (size_t k = 0; k + 2 < tri.size(); k += 3) {
            uint32_t x = tri[k], y = tri[k + 1], z = tri[k + 2];
            Vector3 c = cross(pts[ids[y]] - pts[ids[x]], pts[ids[z]] - pts[ids[x]]);
            if (dot(c, n) < 0) std::swap(y, z);
            r.capArea += length(c) * 0.5f;
            for (uint32_t q : {x, y, z}) r.below.i.push_back(bb + q);
            for (uint32_t q : {x, z, y}) r.above.i.push_back(ba + q);
        }
    }
    return r;
}
