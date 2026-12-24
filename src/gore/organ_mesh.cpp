#include "gore/organ_mesh.h"
#include <functional>

namespace {
constexpr uint8_t CAP_MARK = 14;   // temporary surf id used while slicing

float hash3(int x, int y, int z) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xFFFF) / 65535.f;
}
float noise(Vector3 p) {
    int x = (int)floorf(p.x), y = (int)floorf(p.y), z = (int)floorf(p.z);
    float fx = p.x - x, fy = p.y - y, fz = p.z - z;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy); fz = fz * fz * (3 - 2 * fz);
    auto L = [](float a, float b, float t) { return a + (b - a) * t; };
    return L(L(L(hash3(x, y, z), hash3(x + 1, y, z), fx), L(hash3(x, y + 1, z), hash3(x + 1, y + 1, z), fx), fy),
             L(L(hash3(x, y, z + 1), hash3(x + 1, y, z + 1), fx), L(hash3(x, y + 1, z + 1), hash3(x + 1, y + 1, z + 1), fx), fy), fz);
}
float sstep(float a, float b, float x) { float t = saturate((x - a) / (b - a)); return t * t * (3 - 2 * t); }
uint8_t shadeOf(float f) { return (uint8_t)std::clamp(f * 128.f, 12.f, 150.f); }

using Fn = std::function<Vector3(Vector3 dir, float& shade)>;
CpuMesh blob(int seg, int rings, const Fn& f) {
    CpuMesh m = meshEllipsoid({1, 1, 1}, seg, rings, SURF_SKIN);
    for (auto& v : m.v) { float s = 1; v.p = f(v.p, s); v.shade = shadeOf(s); }
    smoothNormals(m);
    return m;
}
CpuMesh tube(std::vector<Vector3> p, std::vector<float> r, int ring, float shade = 1) {
    CpuMesh m; std::vector<uint8_t> s(p.size(), shadeOf(shade));
    appendTube(m, p.data(), r.data(), s.data(), (int)p.size(), ring, SURF_SKIN);
    return m;
}
void add(OrganShape& o, CpuMesh m, Color c) {
    o.tint[o.parts] = c;
    o.mesh[o.parts++] = std::make_shared<CpuMesh>(std::move(m));
}
void finish(OrganShape& o) {   // half extents about the origin
    Vector3 h{};
    for (int k = 0; k < o.parts; k++) for (auto& v : o.mesh[k]->v) h = Vector3Max(h, {fabsf(v.p.x), fabsf(v.p.y), fabsf(v.p.z)});
    o.half = h;
}

CpuMesh brainHalf(float side) {
    const Vector3 h{.037f, .048f, .080f};
    CpuMesh m = blob(76, 54, [&](Vector3 d, float& s) {
        Vector3 p = d * h;
        float medial = 1;
        if (p.x * side < 0) { p.x *= .16f; medial = .5f; }
        if (d.y < -.1f) p.y *= .82f;
        Vector3 q = p * 46.f + Vector3{side * 3 + 11, 5, 7};
        float w = noise(q) + .45f * noise(q * 2.1f);
        float t = w * 4.6f, c = fabsf(t - floorf(t) - .5f) * 2;      // isolines of noise = meandering folds
        float groove = 1 - sstep(.10f, .55f, c);
        // the lateral fissure
        float fis = 1 - sstep(.002f, .007f, fabsf(p.y + .010f - p.z * .25f + .004f * sinf(p.z * 90)));
        groove = std::max(groove, fis * (d.x * side > .2f ? 1.f : 0.f));
        s = 1.05f - .74f * groove;
        return p * (1 - .085f * groove * medial);
    });
    CpuMesh cb = blob(28, 26, [&](Vector3 d, float& s) {              // cerebellum
        Vector3 p = d * Vector3{.027f, .021f, .027f};
        if (p.x * side < 0) p.x *= .3f;
        float g = 1 - sstep(.0f, .6f, fabsf(sinf(p.y * 460 + p.z * 60)));
        s = .92f - .55f * g;
        return p * (1 - .06f * g) + Vector3{side * .012f, -.047f, -.046f};
    });
    m.append(cb);
    return m;
}

OrganShape make(OrganKind k, int var) {
    OrganShape o;
    Rng r(911 + k * 31 + var);
    auto rough = [](Vector3 p, float f, float a, float o2 = 0) { return (noise(p * f + Vector3{o2 + 9, 4, 2}) - .5f) * a; };
    switch (k) {
    case OG_BRAIN_L: case OG_BRAIN_R: {
        float side = k == OG_BRAIN_L ? 1.f : -1.f;
        add(o, brainHalf(side), {232, 158, 148, 255});
        if (k == OG_BRAIN_L) add(o, tube({{0, -.03f, -.02f}, {-.004f, -.055f, -.026f}, {-.004f, -.085f, -.032f}, {-.002f, -.105f, -.034f}}, {.012f, .013f, .010f, .008f}, 8), {236, 206, 176, 255});
        o.cap = {244, 214, 194, 255}; o.soft = .75f; break;
    }
    case OG_EYE_L: case OG_EYE_R: {
        const float R = .0155f;
        add(o, blob(16, 12, [&](Vector3 d, float& s) { s = 1.1f - .15f * sstep(.4f, -1, d.z); return d * R; }), {246, 238, 222, 255});
        add(o, blob(12, 8, [&](Vector3 d, float& s) { s = .5f; return Vector3{d.x * R * .52f, d.y * R * .52f, R * .80f + d.z * R * .29f}; }), {34, 26, 22, 255});
        add(o, tube({{0, 0, -R * .85f}, {.001f, -.001f, -R * 1.4f}, {.003f, -.004f, -R * 2.0f}}, {.0042f, .0034f, .0036f}, 6), {206, 96, 84, 255});
        o.cap = {200, 160, 150, 255}; o.soft = .25f; break;
    }
    case OG_TONGUE:
        add(o, blob(20, 14, [&](Vector3 d, float& s) {
            Vector3 p = d * Vector3{.024f, .012f, .048f};
            float g = 1 - sstep(.0f, .25f, fabsf(d.x)); if (d.y > 0) { p.y -= g * .004f; s = 1 - .4f * g; }
            p.x *= 1 - .35f * sstep(.3f, 1, d.z);
            p.y += .012f * sstep(0, 1, -d.z);
            return p; }), {206, 92, 92, 255});
        o.cap = {160, 30, 30, 255}; o.soft = .8f; break;
    case OG_HEART: {
        CpuMesh m = blob(30, 24, [&](Vector3 d, float& s) {
            float y = d.y, w = y > 0 ? 1 - .12f * y * y : 1 - .28f * y * y;
            Vector3 p{d.x * .044f * w + .012f * sstep(.3f, -1, y), y * .060f, d.z * .037f * w};
            float a = atan2f(d.z, d.x);
            float v1 = fabsf(a - 1.2f - y * .8f - .12f * sinf(y * 9)), v2 = fabsf(y - .32f - .08f * sinf(a * 3));
            float g = std::max(1 - sstep(.03f, .13f, v1), 1 - sstep(.02f, .09f, v2));      // coronary grooves
            s = 1 - .6f * g;
            return p * (1 - .05f * g + rough(p, 60, .05f)); });
        add(o, std::move(m), {158, 24, 26, 255});
        CpuMesh t = tube({{-.002f, .045f, 0}, {-.004f, .068f, 0}, {-.012f, .084f, -.004f}, {-.027f, .088f, -.008f}, {-.038f, .078f, -.010f}}, {.014f, .0135f, .013f, .012f, .0115f}, 9);
        t.append(tube({{.014f, .040f, .008f}, {.018f, .064f, .010f}, {.028f, .076f, .010f}}, {.012f, .0115f, .010f}, 8));
        t.append(tube({{-.028f, .036f, -.006f}, {-.034f, .060f, -.008f}, {-.036f, .076f, -.006f}}, {.010f, .0095f, .010f}, 8));
        add(o, std::move(t), {214, 118, 100, 255});
        o.cap = {104, 12, 16, 255}; o.soft = .4f; break;
    }
    case OG_LUNG_L: case OG_LUNG_R: {
        float side = k == OG_LUNG_L ? 1.f : -1.f;
        add(o, blob(32, 26, [&](Vector3 d, float& s) {
            float y = d.y, w = 1 - .42f * sstep(-.2f, 1, y);
            Vector3 p{d.x * .054f * w, y * .112f, d.z * .070f * w};
            if (p.x * side < 0) p.x *= .55f;
            p.y += -.02f * sstep(.0f, 1, -y) * d.x * side;
            float f = 1 - sstep(.004f, .012f, fabsf(p.y + .012f + p.z * .75f + .006f * sinf(p.x * 90)));   // lobe fissure
            float f2 = side < 0 ? 1 - sstep(.004f, .011f, fabsf(p.y - .028f - p.z * .12f)) : 0; if (d.z < 0) f2 = 0;
            f = std::max(f, f2);
            float cell = noise(p * 150.f);
            s = (1 - .6f * f) * (.80f + .32f * cell);
            return p * (1 - .12f * f + rough(p, 40, .05f)); }), {224, 132, 128, 255});
        add(o, tube({{-side * .020f, .020f, 0}, {-side * .040f, .034f, 0}, {-side * .052f, .052f, 0}}, {.0085f, .0085f, .009f}, 8), {238, 206, 178, 255});
        o.cap = {196, 74, 78, 255}; o.soft = .9f; break;
    }
    case OG_LIVER:
        add(o, blob(34, 22, [&](Vector3 d, float& s) {
            float thick = 1 - .62f * sstep(-.5f, 1, d.x);                                  // tapers to the left lobe
            Vector3 p{d.x * .100f, d.y * .050f * thick + .012f * d.x * d.x, d.z * .064f * (1 - .25f * sstep(0, 1, d.x))};
            float g = 1 - sstep(.004f, .012f, fabsf(p.x - .022f + p.z * .15f));
            if (d.y < -.2f) g *= 1.3f;
            s = 1.0f - .55f * saturate(g);
            if (p.y < 0) p.y *= .7f;
            return p * (1 - .07f * saturate(g) + rough(p, 35, .06f)); }), {122, 38, 26, 255});
        add(o, blob(12, 10, [&](Vector3 d, float&) { return Vector3{.012f + d.x * .013f, -.030f + d.y * .011f, .040f + d.z * .024f}; }), {92, 112, 46, 255});
        o.cap = {88, 20, 16, 255}; o.soft = 1; break;
    case OG_STOMACH:
        add(o, blob(30, 26, [&](Vector3 d, float& s) {
            float t = d.y * 1.35f, w = .040f - .013f * sstep(-.1f, -1, d.y);              // J-shaped sack
            float c = sqrtf(std::max(0.f, 1 - d.y * d.y));
            Vector3 rad = c > 1e-4f ? Vector3{d.x / c, 0, d.z / c} : Vector3{};
            auto spine = [](float u) { return Vector3{.034f * cosf(u * 1.1f) - .022f, .062f * sinf(u * .9f), 0}; };
            Vector3 mid = spine(t), T = normalize(spine(t + .01f) - spine(t - .01f)), N{T.y, -T.x, 0};
            float a = atan2f(rad.z, rad.x);
            float g = 1 - sstep(.0f, .5f, fabsf(sinf(a * 3 + d.y * 4)));
            s = 1 - .34f * g;
            return mid + (N * rad.x + Vector3{0, 0, rad.z}) * (w * sqrtf(c) * (1 - .05f * g)) + T * (.010f * d.y * d.y * d.y); }), {222, 146, 116, 255});
        add(o, tube({{-.004f, .044f, 0}, {-.012f, .070f, 0}, {-.010f, .094f, -.004f}}, {.0095f, .008f, .0085f}, 8), {200, 96, 86, 255});
        o.cap = {176, 96, 62, 255}; o.soft = 1; break;
    case OG_SPLEEN:
        add(o, blob(18, 14, [&](Vector3 d, float& s) { Vector3 p = d * Vector3{.017f, .052f, .032f}; if (p.x > 0) p.x *= .5f; p.x += d.y * d.y * .010f; s = .9f + .2f * noise(p * 90.f); return p; }), {104, 24, 44, 255});
        o.cap = {90, 10, 26, 255}; o.soft = .8f; break;
    case OG_KIDNEY_L: case OG_KIDNEY_R: {
        float side = k == OG_KIDNEY_L ? 1.f : -1.f;
        add(o, blob(22, 18, [&](Vector3 d, float& s) {
            Vector3 p = d * Vector3{.027f, .054f, .023f};
            p.x += side * -.014f * d.y * d.y;
            float dent = sstep(.35f, 1, -d.x * side) * (1 - sstep(.0f, .6f, fabsf(d.y)));
            p.x += side * dent * .016f; s = 1 - .5f * dent;
            return p; }), {142, 44, 38, 255});
        add(o, tube({{-side * .010f, 0, 0}, {-side * .026f, -.006f, 0}, {-side * .034f, -.026f, 0}, {-side * .036f, -.060f, .003f}}, {.0055f, .0045f, .0035f, .0035f}, 6), {228, 176, 130, 255});
        o.cap = {202, 96, 78, 255}; o.soft = .55f; break;
    }
    case OG_RIB: {
        std::vector<Vector3> p; std::vector<float> w; int n = 9; float R = .10f + var * .012f, span = .8f + .16f * var;
        for (int j = 0; j < n; j++) { float a = (j / (n - 1.f) - .5f) * span; p.push_back({sinf(a) * R, (cosf(a) - 1) * R + .01f, .008f * a * a}); w.push_back(j == 0 || j == n - 1 ? .0035f : .0072f); }
        CpuMesh m = tube(p, w, 7);
        for (auto& v : m.v) { v.p.z *= 1.35f; if (fabsf(v.p.x) > R * sinf(span * .46f)) v.p += r.unit() * .003f; }
        smoothNormals(m);
        add(o, std::move(m), {236, 218, 176, 255});
        o.cap = {150, 44, 34, 255}; break;
    }
    case OG_VERTEBRA: {
        CpuMesh m = blob(14, 10, [&](Vector3 d, float& s) { float c = std::max(fabsf(d.y), .6f); s = .9f; return Vector3{d.x * .024f, std::clamp(d.y / c * .012f, -.012f, .012f), d.z * .019f}; });
        m.append(tube({{0, 0, -.012f}, {0, -.004f, -.030f}, {0, -.014f, -.050f}}, {.010f, .006f, .003f}, 6));
        for (float sd : {-1.f, 1.f}) m.append(tube({{sd * .010f, 0, -.016f}, {sd * .026f, .002f, -.024f}, {sd * .038f, .003f, -.030f}}, {.007f, .005f, .0035f}, 6));
        add(o, std::move(m), {232, 212, 168, 255});
        o.cap = {150, 50, 40, 255}; break;
    }
    case OG_SPLINTER: {
        float L = r.range(.022f, .05f), R = r.range(.004f, .0085f);
        CpuMesh m = tube({{0, -L, 0}, {r.range(-.004f, .004f), -L * .35f, 0}, {0, L * .3f, r.range(-.004f, .004f)}, {r.range(-.005f, .005f), L, 0}}, {R * .15f, R, R * .85f, R * .08f}, 5);
        for (auto& v : m.v) v.p.z *= .6f;
        smoothNormals(m);
        add(o, std::move(m), {240, 222, 182, 255}); o.cap = {150, 40, 32, 255}; break;
    }
    case OG_TOOTH: {
        CpuMesh m = blob(9, 8, [&](Vector3 d, float& s) { float root = sstep(.1f, -1, d.y); s = 1.1f - .3f * root; return Vector3{d.x * .0058f * (1 - .55f * root), d.y * .0105f, d.z * .0050f * (1 - .6f * root)}; });
        add(o, std::move(m), {250, 240, 210, 255}); o.cap = {220, 190, 150, 255}; break;
    }
    case OG_SKULL: {   // curved plate with a ragged outline
        const int S = 12, RN = 3; const float R = .082f, th = .0055f; float size = r.range(.30f, .52f);
        float rim[S]; for (auto& x : rim) x = size * r.range(.6f, 1.15f);
        CpuMesh m;
        for (int layer = 0; layer < 2; layer++) {
            float rr = R - layer * th;
            m.v.push_back({{0, rr, 0}, {}, SURF_SKIN, 128});
            for (int j = 1; j <= RN; j++) for (int s = 0; s < S; s++) {
                float a = 2 * PI * s / S, t = rim[s] * j / RN;
                m.v.push_back({{sinf(t) * cosf(a) * rr, cosf(t) * rr, sinf(t) * sinf(a) * rr * 1.1f}, {}, SURF_SKIN, (uint8_t)(layer ? 90 : 128)});
            }
        }
        uint32_t B = 1 + RN * S;
        auto id = [&](int layer, int j, int s) { return (uint32_t)(layer * B + (j ? 1 + (j - 1) * S + s % S : 0)); };
        auto tri = [&](uint32_t a, uint32_t b, uint32_t c, bool flip) { m.i.push_back(a); m.i.push_back(flip ? c : b); m.i.push_back(flip ? b : c); };
        for (int layer = 0; layer < 2; layer++) for (int s = 0; s < S; s++) {
            tri(id(layer, 0, 0), id(layer, 1, s + 1), id(layer, 1, s), layer);
            for (int j = 1; j < RN; j++) { tri(id(layer, j, s), id(layer, j, s + 1), id(layer, j + 1, s + 1), layer); tri(id(layer, j, s), id(layer, j + 1, s + 1), id(layer, j + 1, s), layer); }
        }
        for (int s = 0; s < S; s++) { tri(id(0, RN, s), id(0, RN, s + 1), id(1, RN, s + 1), false); tri(id(0, RN, s), id(1, RN, s + 1), id(1, RN, s), false); }
        Vector3 c = m.centroid();
        for (auto& v : m.v) v.p -= c;
        smoothNormals(m);
        add(o, std::move(m), {240, 224, 186, 255}); o.cap = {170, 60, 44, 255}; break;
    }
    case OG_CHUNK: {
        float R = r.range(.014f, .026f); float off = var * 7.f;
        add(o, blob(16, 12, [&](Vector3 d, float& s) { float f = noise(d * 2.2f + Vector3{off, 3, 1}); float g = noise(d * 7.f + Vector3{off, 1, 5}); s = .6f + .6f * g; return d * Vector3{R * 1.3f, R * .75f, R} * (.65f + .75f * f + .12f * g); }), {168, 26, 26, 255});
        if (var & 1) add(o, blob(12, 8, [&](Vector3 d, float& s) { s = 1; return Vector3{d.x * R * .95f, -R * .42f + d.y * R * .3f, d.z * R * .8f} * (.8f + .35f * noise(d * 3.f)); }), {240, 200, 118, 255});
        o.cap = {150, 18, 20, 255}; o.soft = .6f; break;
    }
    case OG_BRAINBIT: {
        float R = r.range(.011f, .020f), off = var * 5.f;
        add(o, blob(18, 14, [&](Vector3 d, float& s) { float f = noise(d * 1.8f + Vector3{off, 0, 4}); float t = (noise(d * 2.6f + Vector3{off, 9, 9})) * 5; float c = 1 - sstep(.1f, .6f, fabsf(t - floorf(t) - .5f) * 2); s = 1.05f - .65f * c; return d * Vector3{R * 1.2f, R * .8f, R} * (.65f + .7f * f - .1f * c); }), {232, 160, 150, 255});
        o.cap = {244, 214, 194, 255}; o.soft = .8f; break;
    }
    default: o.wet = false; break;
    }
    finish(o);
    return o;
}
}  // namespace

void smoothNormals(CpuMesh& m) {
    for (auto& v : m.v) v.n = {};
    for (size_t k = 0; k + 2 < m.i.size(); k += 3) {
        Vtx &a = m.v[m.i[k]], &b = m.v[m.i[k + 1]], &c = m.v[m.i[k + 2]];
        Vector3 n = cross(b.p - a.p, c.p - a.p);
        a.n += n; b.n += n; c.n += n;
    }
    for (auto& v : m.v) v.n = normalize(v.n);
}

void appendTube(CpuMesh& m, const Vector3* p, const float* rad, const uint8_t* shade, int n, int ring, uint8_t surf) {
    if (n < 2) return;
    uint32_t base = (uint32_t)m.v.size();
    Vector3 T = normalize(p[1] - p[0]);
    Vector3 U = normalize(cross(T, fabsf(T.y) < .9f ? Vector3{0, 1, 0} : Vector3{1, 0, 0}));
    float cs[16], sn[16];
    ring = std::clamp(ring, 3, 16);
    for (int s = 0; s < ring; s++) { cs[s] = cosf(2 * PI * s / ring); sn[s] = sinf(2 * PI * s / ring); }
    for (int k = 0; k < n; k++) {
        Vector3 t = normalize(p[std::min(k + 1, n - 1)] - p[std::max(k - 1, 0)], T);
        U = normalize(U - t * dot(U, t), fabsf(t.y) < .9f ? normalize(cross(t, {0, 1, 0})) : normalize(cross(t, {1, 0, 0})));   // parallel transport
        T = t;
        Vector3 V = cross(t, U);
        for (int s = 0; s < ring; s++) {
            Vector3 d = U * cs[s] + V * sn[s];
            m.v.push_back({p[k] + d * rad[k], d, surf, shade[k]});
        }
        if (k) {
            uint32_t a = base + (uint32_t)(k - 1) * ring, b = a + ring;
            for (int s = 0; s < ring; s++) {
                uint32_t s1 = (uint32_t)((s + 1) % ring), s0 = (uint32_t)s;
                for (uint32_t q : {a + s0, a + s1, b + s1, a + s0, b + s1, b + s0}) m.i.push_back(q);
            }
        }
    }
    Vector3 t0 = normalize(p[0] - p[1]), t1 = normalize(p[n - 1] - p[n - 2]);
    uint32_t c0 = (uint32_t)m.v.size();
    m.v.push_back({p[0] + t0 * (rad[0] * .5f), t0, surf, (uint8_t)(shade[0] * .8f)});
    m.v.push_back({p[n - 1] + t1 * (rad[n - 1] * .5f), t1, surf, (uint8_t)(shade[n - 1] * .8f)});
    uint32_t e = base + (uint32_t)(n - 1) * ring;
    for (int s = 0; s < ring; s++) {
        uint32_t s1 = (uint32_t)((s + 1) % ring), s0 = (uint32_t)s;
        for (uint32_t q : {c0, base + s1, base + s0, c0 + 1, e + s0, e + s1}) m.i.push_back(q);
    }
}

const OrganShape& organShape(OrganKind k, int var) {
    static const std::vector<OrganShape> lib = [] {
        std::vector<OrganShape> l;
        for (int q = 0; q < OG_COUNT; q++) for (int v = 0; v < OG_VARIANTS; v++)
            l.push_back(q < OG_UNIQUE && v ? l[l.size() - v] : make((OrganKind)q, v));
        return l;
    }();
    return lib[(size_t)std::min<int>(k, OG_COUNT - 1) * OG_VARIANTS + (size_t)(var & (OG_VARIANTS - 1))];
}

bool sliceOrgan(const OrganShape& s, Vector3 n, float d, OrganShape& below, OrganShape& above, Vector3& offB, Vector3& offA) {
    CpuMesh side[2], caps[2];
    OrganShape* out[2] = {&below, &above};
    Vector3* off[2] = {&offB, &offA};
    for (int q = 0; q < 2; q++) { *out[q] = OrganShape{}; out[q]->cap = s.cap; out[q]->soft = s.soft; out[q]->wet = s.wet; }
    for (int k = 0; k < s.parts; k++) {
        SplitResult r = splitMesh(*s.mesh[k], n, d, CAP_MARK);
        CpuMesh* src[2] = {&r.below, &r.above};
        for (int q = 0; q < 2; q++) {
            CpuMesh body; std::vector<int> mb(src[q]->v.size(), -1), mc(src[q]->v.size(), -1);
            for (size_t t = 0; t + 2 < src[q]->i.size(); t += 3) {
                bool cap = src[q]->v[src[q]->i[t]].surf == CAP_MARK && src[q]->v[src[q]->i[t + 1]].surf == CAP_MARK && src[q]->v[src[q]->i[t + 2]].surf == CAP_MARK;
                CpuMesh& dst = cap ? caps[q] : body; auto& mp = cap ? mc : mb;
                for (int c = 0; c < 3; c++) {
                    uint32_t i = src[q]->i[t + c];
                    if (mp[i] < 0) { mp[i] = (int)dst.v.size(); Vtx v = src[q]->v[i]; if (v.surf == CAP_MARK) { v.surf = SURF_SKIN; v.shade = 128; } dst.v.push_back(v); }
                    dst.i.push_back((uint32_t)mp[i]);
                }
            }
            if (body.empty()) continue;
            if (out[q]->parts < OrganShape::PARTS - 1) add(*out[q], std::move(body), s.tint[k]);
        }
    }
    for (int q = 0; q < 2; q++) {
        if (!out[q]->parts) return false;
        if (!caps[q].empty()) add(*out[q], std::move(caps[q]), s.cap);
        Vector3 lo{1e9f, 1e9f, 1e9f}, hi = Vector3Negate(lo);
        for (int k = 0; k < out[q]->parts; k++) { Vector3 a, b; out[q]->mesh[k]->bounds(a, b); lo = Vector3Min(lo, a); hi = Vector3Max(hi, b); }
        *off[q] = (lo + hi) * .5f;
        for (int k = 0; k < out[q]->parts; k++) {
            auto m = std::make_shared<CpuMesh>(*out[q]->mesh[k]);
            for (auto& v : m->v) v.p -= *off[q];
            out[q]->mesh[k] = m;
        }
        out[q]->half = Vector3Max((hi - lo) * .5f, {.002f, .002f, .002f});
    }
    return true;
}

static const OrganSite SITES[] = {
    {OG_BRAIN_L, P_HEAD, {.004f, 1.69f, 0}, .05f}, {OG_BRAIN_R, P_HEAD, {-.004f, 1.69f, 0}, .05f},
    {OG_EYE_L, P_HEAD, {.032f, 1.665f, .083f}, .016f}, {OG_EYE_R, P_HEAD, {-.032f, 1.665f, .083f}, .016f},
    {OG_TONGUE, P_HEAD, {0, 1.585f, .045f}, .03f},
    {OG_HEART, P_CHEST, {.020f, 1.345f, .030f}, .052f}, {OG_LUNG_L, P_CHEST, {.088f, 1.36f, -.005f}, .085f}, {OG_LUNG_R, P_CHEST, {-.088f, 1.36f, -.005f}, .085f},
    {OG_LIVER, P_BELLY, {-.040f, 1.205f, .015f}, .07f}, {OG_STOMACH, P_BELLY, {.060f, 1.190f, .025f}, .055f}, {OG_SPLEEN, P_BELLY, {.112f, 1.20f, -.030f}, .04f},
    {OG_KIDNEY_L, P_BELLY, {.060f, 1.145f, -.052f}, .045f}, {OG_KIDNEY_R, P_BELLY, {-.060f, 1.135f, -.052f}, .045f},
};
const OrganSite* organSites(int& n) { n = (int)(sizeof SITES / sizeof SITES[0]); return SITES; }
Vector3 organLocal(const BodyDef& b, const OrganSite& s) {
    float h = b.height / 1.8f, w = h * b.bulk;
    return s.bind * Vector3{w, h, w} - partInfo(b, s.part).centre;
}
