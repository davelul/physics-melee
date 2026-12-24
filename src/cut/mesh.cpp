#include "cut/mesh.h"
#include <array>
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
// Open-addressing hash from a pair of 64-bit words to an int, sized once. Much cheaper than std::map here.
struct Hash {
    struct Slot { uint64_t a, b; int v; };
    std::vector<Slot> s; size_t mask;
    explicit Hash(size_t n) { size_t c = 16; while (c < n * 2) c *= 2; s.assign(c, {0, 0, -1}); mask = c - 1; }
    int& at(uint64_t a, uint64_t b) {   // -1 when new
        if (++count * 3 > s.size() * 2) grow();
        return find(a, b);
    }
private:
    size_t count = 0;
    int& find(uint64_t a, uint64_t b) {
        size_t h = (size_t)((a * 0x9E3779B97F4A7C15ull ^ (b + 0x7F4A7C15ull) * 0xBF58476D1CE4E5B9ull) >> 20) & mask;
        while (s[h].v >= 0 && (s[h].a != a || s[h].b != b)) h = (h + 1) & mask;
        s[h].a = a; s[h].b = b;
        return s[h].v;
    }
    void grow() {
        std::vector<Slot> o; o.swap(s);
        s.assign(o.size() * 2, {0, 0, -1}); mask = s.size() - 1; count = 1;
        for (auto& e : o) if (e.v >= 0) { find(e.a, e.b) = e.v; count++; }
    }
};
struct Weld {   // points closer than ~5 micron become one
    Hash h; std::vector<Vector3> pts;
    explicit Weld(size_t n) : h(n) { pts.reserve(n); }
    int add(Vector3 p) {
        auto q = [](float f) { return (uint64_t)(llroundf(f * 2e5f) + (1ll << 31)); };
        int& v = h.at(q(p.x) << 32 | (q(p.y) & 0xFFFFFFFF), q(p.z));
        if (v < 0) { v = (int)pts.size(); pts.push_back(p); }
        return v;
    }
};
bool posLess(Vector3 a, Vector3 b) { return a.x != b.x ? a.x < b.x : a.y != b.y ? a.y < b.y : a.z < b.z; }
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
    Weld weld(256);
    struct Seg { int from, to; bool used; };
    std::vector<Seg> segs;
    struct Cut { uint32_t b, a; Vector3 p; int w; };
    Hash cutIndex(256);
    std::vector<Cut> cutPts;
    auto cutEdge = [&](uint32_t i0, uint32_t i1) -> Cut {
        if (i0 > i1) std::swap(i0, i1);
        int& at = cutIndex.at(i0, i1);
        if (at >= 0) return cutPts[at];
        // Duplicated vertices (hard edges) must give bit-identical points, so interpolate in an order set by position
        uint32_t lo = i0, hi = i1;
        if (posLess(m.v[hi].p, m.v[lo].p)) std::swap(lo, hi);
        const Vtx &p = m.v[lo], &q = m.v[hi];
        float t = sd[lo] / (sd[lo] - sd[hi]);
        Vtx c = p; c.p = lerp(p.p, q.p, t); c.n = normalize(lerp(p.n, q.n, t), p.n);
        c.shade = (uint8_t)(p.shade + (q.shade - p.shade) * t);
        int w = weld.add(c.p);
        c.p = weld.pts[w];   // welded points really coincide: cutting a cut mesh stays watertight
        at = (int)cutPts.size();
        cutPts.push_back({(uint32_t)r.below.v.size(), (uint32_t)r.above.v.size(), c.p, w});
        r.below.v.push_back(c); r.above.v.push_back(c);
        return cutPts.back();
    };
    r.below.i.reserve(m.i.size()); r.above.i.reserve(m.i.size());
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
        if (c1.w != c2.w) for (uint32_t k : {put(lone, mL, L), l1, l2}) lone.i.push_back(k);   // else: a needle of no area
        uint32_t pa = put(pair, mP, A), pb = put(pair, mP, B);
        // shorter diagonal: repeated cuts would otherwise breed needles
        if (length(m.v[A].p - c2.p) <= length(m.v[B].p - c1.p)) for (uint32_t k : {pa, pb, p2, pa, p2, p1}) pair.i.push_back(k);
        else for (uint32_t k : {pa, pb, p1, pb, p2, p1}) pair.i.push_back(k);
        // boundary direction so that the loop is CCW around +n as seen by the lower half's cap
        const int w1 = c1.w, w2 = c2.w;
        if (w1 != w2) segs.push_back(lonelyUp ? Seg{w1, w2, false} : Seg{w2, w1, false});
    }
    std::vector<Vector3>& pts = weld.pts;
    std::vector<int> first(pts.size() + 1, 0);   // segments sorted by start point
    for (auto& s : segs) first[s.from + 1]++;
    for (size_t k = 1; k < first.size(); k++) first[k] += first[k - 1];
    {
        std::vector<Seg> sorted(segs.size()); std::vector<int> at(first.begin(), first.end() - 1);
        for (auto& s : segs) sorted[at[s.from]++] = s;
        segs.swap(sorted);
    }
    // Chain segments into loops
    Vector3 ux = normalize(fabsf(n.y) < 0.9f ? cross(Vector3{0, 1, 0}, n) : cross(Vector3{1, 0, 0}, n)), uy = cross(n, ux);
    using P2 = std::array<double, 2>;
    struct Loop { std::vector<int> id; std::vector<P2> p; double area = 0; };
    std::vector<Loop> loops;
    for (size_t s0 = 0; s0 < segs.size(); s0++) {
        if (segs[s0].used) continue;
        Loop l;
        int start = segs[s0].from, cur = start;
        while (true) {
            int f = first[cur];
            while (f < first[cur + 1] && segs[f].used) f++;
            if (f == first[cur + 1]) break;
            segs[f].used = true;
            l.id.push_back(cur);
            cur = segs[f].to;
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
    std::vector<int> cap;   // triangles of the lower half's cap, indices into pts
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
        for (uint32_t k : tri) cap.push_back(ids[k]);
    }
    // Earcut skips spikes and gives up where crumpled plate crosses itself. Whatever part of the outline its triangles left
    // open forms closed loops again; fan those, so that both halves are watertight and can be cut on.
    {
        Hash edge(segs.size() * 3 + cap.size());
        struct E { int a, b, n; };          // a < b, n > 0: a->b still needed
        std::vector<E> es;
        auto need = [&](int a, int b, int n) {
            if (a == b) return;
            if (a > b) std::swap(a, b), n = -n;
            int& at = edge.at((uint64_t)a, (uint64_t)b);
            if (at < 0) { at = (int)es.size(); es.push_back({a, b, 0}); }
            es[at].n += n;
        };
        for (size_t k = 0; k + 2 < cap.size(); k += 3) {
            int x = cap[k], y = cap[k + 1], z = cap[k + 2];
            if (dot(cross(pts[y] - pts[x], pts[z] - pts[x]), n) < 0) std::swap(cap[k + 1], cap[k + 2]), std::swap(y, z);
            need(x, y, -1); need(y, z, -1); need(z, x, -1);
        }
        for (auto& s : segs) need(s.from, s.to, 1);
        std::vector<std::pair<int, int>> open;
        for (auto& e : es) for (int k = 0; k < abs(e.n); k++) e.n > 0 ? open.push_back({e.a, e.b}) : open.push_back({e.b, e.a});
        std::sort(open.begin(), open.end());
        std::vector<char> done(open.size(), 0);
        for (size_t s = 0; s < open.size(); s++) {
            if (done[s]) continue;
            std::vector<int> l;
            int start = open[s].first, cur = start;
            while (true) {
                auto it = std::lower_bound(open.begin(), open.end(), std::pair<int, int>{cur, -1});
                size_t f = it - open.begin();
                while (f < open.size() && open[f].first == cur && done[f]) f++;
                if (f == open.size() || open[f].first != cur) break;
                done[f] = 1; l.push_back(cur); cur = open[f].second;
                if (cur == start) break;
            }
            for (size_t k = 1; k + 1 < l.size(); k++) cap.insert(cap.end(), {l[0], l[k], l[k + 1]});
        }
    }
    uint32_t bb = (uint32_t)r.below.v.size(), ba = (uint32_t)r.above.v.size();
    for (auto& p : pts) { r.below.v.push_back({p, n, capSurf, 128}); r.above.v.push_back({p, Vector3Negate(n), capSurf, 128}); }
    for (size_t k = 0; k + 2 < cap.size(); k += 3) {
        uint32_t x = cap[k], y = cap[k + 1], z = cap[k + 2];
        r.capArea += dot(cross(pts[y] - pts[x], pts[z] - pts[x]), n) * 0.5f;
        for (uint32_t q : {x, y, z}) r.below.i.push_back(bb + q);
        for (uint32_t q : {x, z, y}) r.above.i.push_back(ba + q);
    }
    return r;
}
