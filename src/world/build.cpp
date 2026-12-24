#include "world/build.h"
#include <array>
#include <numeric>
#include <unordered_map>
#include "mapbox/earcut.hpp"

namespace mk {
namespace {
struct Key {
    int x, y, z;
    bool operator==(const Key& o) const { return x == o.x && y == o.y && z == o.z; }
};
struct KeyHash {
    size_t operator()(const Key& k) const { return (size_t)((uint32_t)k.x * 73856093u ^ (uint32_t)k.y * 19349663u ^ (uint32_t)k.z * 83492791u); }
};
Key keyOf(V3 p) { return {(int)lroundf(p.x * 2e4f), (int)lroundf(p.y * 2e4f), (int)lroundf(p.z * 2e4f)}; }
}  // namespace

void Soup::tri(V3 a, V3 b, V3 c, uint8_t surf, uint8_t shade) { t.push_back({{a, b, c}, surf, shade}); }
void Soup::quad(V3 a, V3 b, V3 c, V3 d, uint8_t surf, uint8_t shade) {
    // split along the shorter diagonal, keeps bent quads tidy
    if (length(a - c) <= length(b - d) * 1.0001f) { tri(a, b, c, surf, shade); tri(a, c, d, surf, shade); }
    else { tri(a, b, d, surf, shade); tri(b, c, d, surf, shade); }
}
void Soup::cap(const Ring& r, bool flip, uint8_t surf, uint8_t shade) {
    V3 n{};
    for (size_t k = 0; k < r.size(); k++) n += cross(r[k], r[(k + 1) % r.size()]);
    if (length(n) < 1e-10f) return;
    n = normalize(n);
    // Star-shaped outlines get a centre fan; it survives collinear and repeated points, which earcut drops.
    V3 mid{};
    for (auto& p : r) mid += p / (float)r.size();
    bool star = true;
    for (size_t k = 0; k < r.size() && star; k++) star = dot(cross(r[k] - mid, r[(k + 1) % r.size()] - mid), n) > -1e-12f;
    if (star) {
        for (size_t k = 0; k < r.size(); k++) { V3 a = r[k], b = r[(k + 1) % r.size()]; if (flip) std::swap(a, b); tri(mid, a, b, surf, shade); }
        return;
    }
    V3 u = normalize(fabsf(n.y) < .9f ? cross({0, 1, 0}, n) : cross({1, 0, 0}, n)), w = cross(n, u);
    std::vector<std::vector<std::array<double, 2>>> poly(1);
    for (size_t k = 0; k < r.size(); k++) {   // push every point out a hair so that earcut sees no collinear runs
        V3 e = normalize(r[(k + 1) % r.size()] - r[(k + r.size() - 1) % r.size()], {0, 0, 0}), o = cross(e, n);
        double eps = 2e-6 * (1 + (k * 7919 % 13) / 13.0);
        poly[0].push_back({dot(r[k], u) + dot(o, u) * eps, dot(r[k], w) + dot(o, w) * eps});
    }
    auto id = mapbox::earcut<uint32_t>(poly);
    V3 sum{};
    for (size_t k = 0; k + 2 < id.size(); k += 3) sum += cross(r[id[k + 1]] - r[id[k]], r[id[k + 2]] - r[id[k]]);
    if (dot(sum, n) < 0) flip = !flip;
    for (size_t k = 0; k + 2 < id.size(); k += 3) {
        V3 a = r[id[k]], b = r[id[k + 1]], c = r[id[k + 2]];
        if (flip) std::swap(b, c);
        tri(a, b, c, surf, shade);
    }
}
void Soup::loft(const std::vector<Ring>& rg, uint8_t surf, uint8_t shade, bool caps, bool closed) {
    size_t n = rg[0].size(), m = rg.size();
    for (size_t k = 0; k + 1 < m + (closed ? 1 : 0); k++) {
        const Ring &a = rg[k], &b = rg[(k + 1) % m];
        for (size_t j = 0; j < n; j++) { size_t q = (j + 1) % n; quad(a[j], a[q], b[q], b[j], surf, shade); }
    }
    if (caps && !closed) { cap(rg.front(), true, surf, shade); cap(rg.back(), false, surf, shade); }
}

CpuMesh Soup::done(float creaseDeg, bool fixWinding) const {
    std::unordered_map<Key, uint32_t, KeyHash> weld;
    std::vector<V3> pos;
    struct F { uint32_t v[3]; V3 n; float w[3]; uint8_t surf, shade; };
    std::vector<F> f;
    f.reserve(t.size());
    for (auto& s : t) {
        F q{}; q.surf = s.surf; q.shade = s.shade;
        for (int c = 0; c < 3; c++) {
            auto [it, fresh] = weld.try_emplace(keyOf(s.p[c]), (uint32_t)pos.size());
            if (fresh) pos.push_back(s.p[c]);
            q.v[c] = it->second;
        }
        if (q.v[0] == q.v[1] || q.v[1] == q.v[2] || q.v[0] == q.v[2]) continue;
        f.push_back(q);
    }
    if (fixWinding) {
        std::vector<uint32_t> up(pos.size());
        std::iota(up.begin(), up.end(), 0u);
        auto root = [&](uint32_t a) { while (up[a] != a) a = up[a] = up[up[a]]; return a; };
        for (auto& q : f) { up[root(q.v[0])] = root(q.v[1]); up[root(q.v[1])] = root(q.v[2]); }
        std::vector<float> vol(pos.size(), 0.f);
        for (auto& q : f) {
            V3 o = pos[root(q.v[0])];
            vol[root(q.v[0])] += dot(pos[q.v[0]] - o, cross(pos[q.v[1]] - o, pos[q.v[2]] - o));
        }
        for (auto& q : f) if (vol[root(q.v[0])] < 0) std::swap(q.v[1], q.v[2]);
    }
    std::vector<std::vector<uint32_t>> ring(pos.size());
    for (uint32_t k = 0; k < f.size(); k++) {
        F& q = f[k];
        V3 a = pos[q.v[0]], b = pos[q.v[1]], c = pos[q.v[2]];
        q.n = normalize(cross(b - a, c - a), {0, 1, 0});
        V3 e[3] = {normalize(b - a), normalize(c - b), normalize(a - c)};
        for (int j = 0; j < 3; j++) {
            q.w[j] = acosf(std::clamp(-dot(e[(j + 2) % 3], e[j]), -1.f, 1.f));
            ring[q.v[j]].push_back(k);
        }
    }
    CpuMesh m;
    float cs = cosf(creaseDeg * DEG2RAD);
    std::unordered_map<uint64_t, std::vector<uint32_t>> seen;
    for (auto& q : f) for (int j = 0; j < 3; j++) {
        V3 n{};
        for (uint32_t o : ring[q.v[j]]) {
            const F& g = f[o];
            if (dot(g.n, q.n) < cs) continue;
            n += g.n * (g.v[0] == q.v[j] ? g.w[0] : g.v[1] == q.v[j] ? g.w[1] : g.w[2]);
        }
        Vtx x{pos[q.v[j]], normalize(n, q.n), q.surf, q.shade};
        auto& lst = seen[(uint64_t)q.v[j] << 16 | (uint64_t)q.surf << 8 | q.shade];
        uint32_t id = ~0u;
        for (uint32_t c : lst) if (dot(m.v[c].n, x.n) > .9995f) { id = c; break; }
        if (id == ~0u) { id = (uint32_t)m.v.size(); m.v.push_back(x); lst.push_back(id); }
        m.i.push_back(id);
    }
    return m;
}

Quaternion quatTo(V3 up) { return quatFromUpSide(up, fabsf(normalize(up).x) < .9f ? V3{1, 0, 0} : V3{0, 0, -1}); }

CpuMesh lathe(const std::vector<V2>& pr, int seg, uint8_t surf, float crease, float phase, float sx, float sz, uint8_t shade) {
    std::vector<Ring> rg;
    for (auto& p : pr) {
        Ring r;
        for (int k = 0; k < seg; k++) { float a = phase + 2 * PI * k / seg; r.push_back({sinf(a) * p.x * sx, p.y, cosf(a) * p.x * sz}); }
        rg.push_back(r);
    }
    Soup s; s.loft(rg, surf, shade);
    return s.done(crease);
}
CpuMesh cyl(float r, float y0, float y1, int seg, uint8_t surf, float bv, uint8_t shade) {
    if (bv <= 0) return lathe({{r, y0}, {r, y1}}, seg, surf, 50, 0, 1, 1, shade);
    return lathe({{r - bv, y0}, {r, y0 + bv}, {r, y1 - bv}, {r - bv, y1}}, seg, surf, 40, 0, 1, 1, shade);
}

// A chamfered box is a box whose 24 face corners are pulled in; each original corner becomes a triangle.
static CpuMesh chamfered(const V3 corner[8], const float bev[8], uint8_t surf, uint8_t shade) {
    Soup s;
    if (std::all_of(bev, bev + 8, [](float b) { return b <= 0; })) {
        static const int F[6][4] = {{1, 3, 7, 5}, {0, 4, 6, 2}, {2, 6, 7, 3}, {0, 1, 5, 4}, {4, 5, 7, 6}, {0, 2, 3, 1}};
        for (auto& q : F) s.quad(corner[q[0]], corner[q[1]], corner[q[2]], corner[q[3]], surf, shade);
        return s.done(1);
    }
    auto pt = [&](int c, int face) {   // corner c, moved in along the two axes that are not `face`
        V3 p = corner[c];
        for (int ax = 0; ax < 3; ax++) {
            if (ax == face) continue;
            V3 e = corner[c ^ (1 << ax)] - corner[c];
            float l = length(e);
            p += e * (std::min(bev[c], l * .45f) / std::max(l, 1e-6f));
        }
        return p;
    };
    for (int ax = 0; ax < 3; ax++) for (int sd = 0; sd < 2; sd++) {
        int u = 1 << ((ax + 1) % 3), w = 1 << ((ax + 2) % 3), b = sd << ax;
        s.quad(pt(b, ax), pt(b | u, ax), pt(b | u | w, ax), pt(b | w, ax), surf, shade);
    }
    for (int ax = 0; ax < 3; ax++) {   // 12 edges, along ax
        int a1 = (ax + 1) % 3, a2 = (ax + 2) % 3;
        for (int k = 0; k < 4; k++) {
            int c = ((k & 1) << a1) | ((k >> 1) << a2), d = c | (1 << ax);
            s.quad(pt(c, a1), pt(d, a1), pt(d, a2), pt(c, a2), surf, shade);
        }
    }
    for (int c = 0; c < 8; c++) s.tri(pt(c, 0), pt(c, 1), pt(c, 2), surf, shade);
    // orient every face away from the centre (convex)
    CpuMesh m = s.done(1, false);
    V3 mid{}; for (int c = 0; c < 8; c++) mid += corner[c] * .125f;
    Soup o;
    for (size_t k = 0; k < m.i.size(); k += 3) {
        V3 a = m.v[m.i[k]].p, b = m.v[m.i[k + 1]].p, c = m.v[m.i[k + 2]].p;
        if (dot(cross(b - a, c - a), (a + b + c) / 3.f - mid) < 0) std::swap(b, c);
        o.tri(a, b, c, surf, shade);
    }
    return o.done(12, false);
}
CpuMesh box(V3 h, float bevel, uint8_t surf, uint8_t shade) {
    V3 c[8]; float b[8];
    for (int k = 0; k < 8; k++) { c[k] = {k & 1 ? h.x : -h.x, k & 2 ? h.y : -h.y, k & 4 ? h.z : -h.z}; b[k] = bevel; }
    return chamfered(c, b, surf, shade);
}
CpuMesh stone(V3 h, float bevel, Rng& r, float jit, uint8_t surf, float chip) {
    V3 c[8]; float b[8];
    float m = std::min({h.x, h.y, h.z});
    for (int k = 0; k < 8; k++) {
        c[k] = {(k & 1 ? h.x : -h.x) - (k & 1 ? 1 : -1) * r.f() * jit, (k & 2 ? h.y : -h.y) - (k & 2 ? 1 : -1) * r.f() * jit, (k & 4 ? h.z : -h.z) - (k & 4 ? 1 : -1) * r.f() * jit};
        b[k] = bevel * r.range(.6f, 1.5f);
        if (r.chance(chip * .4f)) b[k] = std::min(m * .8f, bevel * r.range(2.5f, 5));
    }
    return chamfered(c, b, surf, (uint8_t)r.range(108, 146));
}

CpuMesh extrude(const std::vector<V2>& in, float z0, float z1, float bevel, uint8_t surf, float crease, uint8_t shade) {
    std::vector<V2> p = in;
    float area = 0;
    size_t n = p.size();
    for (size_t k = 0; k < n; k++) { V2 a = p[k], b = p[(k + 1) % n]; area += a.x * b.y - b.x * a.y; }
    if (area < 0) std::reverse(p.begin(), p.end());
    std::vector<V2> q = p;
    if (bevel > 0) for (size_t k = 0; k < n; k++) {
        V2 a = p[(k + n - 1) % n], b = p[k], c = p[(k + 1) % n];
        V2 e = Vector2Normalize(b - a), g = Vector2Normalize(c - b);
        V2 n1{-e.y, e.x}, n2{-g.y, g.x}, m = n1 + n2;
        float l = std::max(.3f, 1 + n1.x * n2.x + n1.y * n2.y);
        q[k] = b + m * (bevel / l);
    }
    auto ring = [](const std::vector<V2>& s, float z) { Ring r; for (auto& v : s) r.push_back({v.x, v.y, z}); return r; };
    std::vector<Ring> rg;
    if (bevel > 0) { float bz = std::min(bevel, (z1 - z0) * .49f); rg = {ring(q, z0), ring(p, z0 + bz), ring(p, z1 - bz), ring(q, z1)}; }
    else rg = {ring(p, z0), ring(p, z1)};
    Soup s; s.loft(rg, surf, shade);
    return s.done(crease);
}

CpuMesh tube(const std::vector<V3>& path, const std::vector<float>& rad, int seg, uint8_t surf, bool closed, float crease, uint8_t shade) {
    size_t n = path.size();
    std::vector<Ring> rg;
    V3 t0 = normalize(path[1] - (closed ? path[n - 1] : path[0]));
    V3 u = normalize(cross(fabsf(t0.y) < .9f ? V3{0, 1, 0} : V3{1, 0, 0}, t0));
    for (size_t k = 0; k < n; k++) {
        V3 a = path[k ? k - 1 : closed ? n - 1 : 0], b = path[k + 1 < n ? k + 1 : closed ? 0 : n - 1];
        V3 t = normalize(b - a, t0);
        u = normalize(u - t * dot(u, t), u);
        V3 w = cross(t, u);
        float r = rad[std::min(k, rad.size() - 1)];
        Ring g;
        for (int j = 0; j < seg; j++) { float q = 2 * PI * j / seg; g.push_back(path[k] + (u * cosf(q) + w * sinf(q)) * r); }
        rg.push_back(g);
    }
    Soup s; s.loft(rg, surf, shade, true, closed);
    return s.done(crease);
}
CpuMesh tube(const std::vector<V3>& path, float r, int seg, uint8_t surf, bool closed, uint8_t shade) { return tube(path, std::vector<float>{r}, seg, surf, closed, 50, shade); }

CpuMesh chain(V3 a, V3 b, float link, float r, uint8_t surf, float sag) {
    float len = length(b - a), pitch = link * .72f;
    int n = std::max(1, (int)(len / pitch + .5f));
    std::vector<V3> loop;
    float hw = link * .3f, hl = link * .5f;
    for (auto p : {V2{-hw, -hl + hw}, V2{-hw * .6f, -hl}, V2{hw * .6f, -hl}, V2{hw, -hl + hw}, V2{hw, hl - hw}, V2{hw * .6f, hl}, V2{-hw * .6f, hl}, V2{-hw, hl - hw}}) loop.push_back({p.x, p.y, 0});
    CpuMesh one = tube(loop, r, 4, surf, true), m;
    auto pt = [&](float t) { return lerp(a, b, t) - V3{0, sag * 4 * t * (1 - t), 0}; };
    for (int k = 0; k < n; k++) {
        V3 p = pt((float)k / n), q = pt((k + 1.f) / n);
        Quaternion rot = QuaternionMultiply(quatTo(q - p), quatYaw(k & 1 ? PI / 2 : 0));
        m.append(one, {(p + q) * .5f, rot});
    }
    return m;
}
CpuMesh ball(V3 r, int seg, int rings, uint8_t surf, uint8_t shade) {
    CpuMesh m = meshEllipsoid(r, seg, rings, surf);
    for (auto& v : m.v) v.shade = shade;
    if (m.volume() < 0) for (size_t k = 0; k < m.i.size(); k += 3) std::swap(m.i[k + 1], m.i[k + 2]);
    return m;
}
CpuMesh cone(V3 a, V3 b, float r, int seg, uint8_t surf, float crease, uint8_t shade) {
    CpuMesh m = lathe({{r, 0}, {0, length(b - a)}}, seg, surf, crease, 0, 1, 1, shade);
    return moved(m, {a, quatTo(b - a)});
}
CpuMesh rock(V3 r, int detail, Rng& rng, float rough, uint8_t surf) {
    // convex polyhedron: a cube clipped by random planes
    std::vector<Ring> faces;
    for (int ax = 0; ax < 3; ax++) for (float sg : {-1.f, 1.f}) {
        V3 n{}, u{}, w{}; (&n.x)[ax] = sg; (&u.x)[(ax + 1) % 3] = 1; w = cross(n, u);
        faces.push_back({n - u - w, n + u - w, n + u + w, n - u + w});
    }
    for (int k = 0; k < 9 + detail * 5; k++) {
        V3 n = rng.unit(); float d = rng.range(1 - rough, 1.02f);
        std::vector<Ring> out; Ring rim;
        for (auto& f : faces) {
            Ring o;
            for (size_t a = 0; a < f.size(); a++) {
                V3 p = f[a], q = f[(a + 1) % f.size()]; float dp = dot(p, n) - d, dq = dot(q, n) - d;
                if (dp <= 0) o.push_back(p);
                if ((dp > 0) != (dq > 0)) { V3 x = lerp(p, q, dp / (dp - dq)); o.push_back(x); rim.push_back(x); }
            }
            if (o.size() > 2) out.push_back(o);
        }
        if (rim.size() < 3) continue;
        // points closer than a millimetre become one, in every face that uses them
        Ring rep; for (auto& p : rim) { bool known = false; for (auto& q : rep) known |= length(p - q) < 2e-3f; if (!known) rep.push_back(p); }
        for (auto& f : out) {
            Ring o; for (V3 p : f) { for (auto& q : rep) if (length(p - q) < 2e-3f) { p = q; break; } if (o.empty() || length(o.back() - p) > 1e-6f) o.push_back(p); }
            while (o.size() > 1 && length(o.back() - o[0]) < 1e-6f) o.pop_back();
            f = o;
        }
        std::erase_if(out, [](const Ring& f) { return f.size() < 3; });
        rim = rep; if (rim.size() < 3) continue;
        V3 c{}; for (auto& p : rim) c += p / (float)rim.size();
        V3 u = normalize(rim[0] - c), w = cross(n, u);
        std::sort(rim.begin(), rim.end(), [&](V3 a, V3 b) { return atan2f(dot(a - c, w), dot(a - c, u)) < atan2f(dot(b - c, w), dot(b - c, u)); });
        out.push_back(rim); faces = std::move(out);
    }
    Soup s; uint8_t sh = (uint8_t)rng.range(108, 142);
    for (auto& f : faces) { for (auto& p : f) p = p * r; s.cap(f, false, surf, sh); }
    return s.done(18);
}

std::vector<V3> bezier(V3 a, V3 b, V3 c, V3 d, int n) {
    std::vector<V3> o;
    for (int k = 0; k <= n; k++) { float t = (float)k / n, s = 1 - t; o.push_back(a * (s * s * s) + b * (3 * s * s * t) + c * (3 * s * t * t) + d * (t * t * t)); }
    return o;
}
std::vector<V3> spline(const std::vector<V3>& p, int per) {
    std::vector<V3> o;
    int n = (int)p.size();
    for (int k = 0; k + 1 < n; k++) {
        V3 a = p[std::max(k - 1, 0)], b = p[k], c = p[k + 1], d = p[std::min(k + 2, n - 1)];
        for (int j = 0; j < per; j++) {
            float t = (float)j / per, t2 = t * t, t3 = t2 * t;
            o.push_back((b * 2 + (c - a) * t + (a * 2 - b * 5 + c * 4 - d) * t2 + (b * 3 - a - c * 3 + d) * t3) * .5f);
        }
    }
    o.push_back(p.back());
    return o;
}

void tint(CpuMesh& m, float mul) { for (auto& v : m.v) v.shade = (uint8_t)std::clamp(v.shade * mul, 0.f, 255.f); }
void tintBy(CpuMesh& m, const std::function<float(const Vtx&)>& f) { for (auto& v : m.v) v.shade = (uint8_t)std::clamp(v.shade * f(v), 0.f, 255.f); }
void recalcNormals(CpuMesh& m, float deg, bool fix) {
    Soup s;
    for (size_t k = 0; k + 2 < m.i.size(); k += 3) { const Vtx& a = m.v[m.i[k]]; s.tri(a.p, m.v[m.i[k + 1]].p, m.v[m.i[k + 2]].p, a.surf, a.shade); }
    m = s.done(deg, fix);
}
void warp(CpuMesh& m, const std::function<V3(V3)>& f) { for (auto& v : m.v) v.p = f(v.p); recalcNormals(m, 30); }
void setSurf(CpuMesh& m, uint8_t s) { for (auto& v : m.v) v.surf = s; }
CpuMesh moved(const CpuMesh& m, const Xform& x) { CpuMesh o; o.append(m, x); return o; }
CpuMesh scaled(CpuMesh m, V3 s) {
    for (auto& v : m.v) { v.p = v.p * s; v.n = normalize(v.n / s); }
    if (s.x * s.y * s.z < 0) for (size_t k = 0; k + 2 < m.i.size(); k += 3) std::swap(m.i[k + 1], m.i[k + 2]);
    return m;
}
CpuMesh operator+(CpuMesh a, const CpuMesh& b) { a.append(b); return a; }

void bakeOcclusion(CpuMesh& m, float cell, float reach, float strength) {
    // hashed occupancy grid, limited to the area people walk in
    const float R = 34;
    const int N = (int)(2 * R / cell), H = (int)(14 / cell);
    std::vector<uint8_t> occ((size_t)N * N * H, 0);
    auto idx = [&](V3 p) -> int64_t {
        int x = (int)floorf((p.x + R) / cell), y = (int)floorf((p.y + 2) / cell), z = (int)floorf((p.z + R) / cell);
        return x < 0 || y < 0 || z < 0 || x >= N || z >= N || y >= H ? -1 : ((int64_t)y * N + z) * N + x;
    };
    for (size_t k = 0; k + 2 < m.i.size(); k += 3) {
        V3 a = m.v[m.i[k]].p, b = m.v[m.i[k + 1]].p, c = m.v[m.i[k + 2]].p;
        if (idx(a) < 0 && idx(b) < 0 && idx(c) < 0) continue;
        float l = std::max({length(b - a), length(c - a), length(c - b)});
        int n = std::min(60, (int)(l / (cell * .8f)) + 1);
        for (int i = 0; i <= n; i++) for (int j = 0; j <= n - i; j++) {
            int64_t o = idx(a + (b - a) * ((float)i / n) + (c - a) * ((float)j / n));
            if (o >= 0) occ[(size_t)o] = 1;
        }
    }
    static const V3 D[9] = {{0, 1, 0}, {.8f, .6f, 0}, {-.8f, .6f, 0}, {0, .6f, .8f}, {0, .6f, -.8f}, {.69f, .2f, .69f}, {-.69f, .2f, .69f}, {.69f, .2f, -.69f}, {-.69f, .2f, -.69f}};
    int steps = std::max(1, (int)(reach / cell));
    for (auto& v : m.v) {
        if (v.surf == SURF_GLOW) continue;
        V3 o = v.p + v.n * (cell * 1.5f);
        if (idx(o) < 0) continue;
        V3 t = normalize(cross(fabsf(v.n.y) < .9f ? V3{0, 1, 0} : V3{1, 0, 0}, v.n)), w = cross(v.n, t);
        float hit = 0, tot = 0;
        for (auto& d : D) {
            V3 dir = t * d.x + v.n * d.y + w * d.z;
            tot += d.y + .3f;
            for (int s = 0; s < steps; s++) {
                int64_t q = idx(o + dir * (cell * (s + (s ? .6f : 0))));
                if (q < 0) break;
                if (occ[(size_t)q]) { hit += (d.y + .3f) * (1 - (float)s / steps); break; }
            }
        }
        v.shade = (uint8_t)std::clamp(v.shade * (1 - strength * hit / tot), 0.f, 255.f);
    }
}
}  // namespace mk
