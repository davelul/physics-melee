#include "ui/raster.h"

namespace ui {
Aff Aff::inverse() const {
    float k = 1 / (a * d - b * c);
    Aff r{d * k, -b * k, -c * k, a * k, 0, 0};
    V2 o = r.ap({e, f}); r.e = -o.x; r.f = -o.y;
    return r;
}
float hash1(uint32_t n) {
    n = (n ^ 61) ^ (n >> 16); n *= 9; n ^= n >> 4; n *= 0x27d4eb2d; n ^= n >> 15;
    return (n & 0xFFFFFF) / 16777216.f;
}
float vnoise(float x, float y) {
    float fx = floorf(x), fy = floorf(y); int ix = (int)fx, iy = (int)fy; x -= fx; y -= fy;
    auto h = [](int a, int b) { return hash1((uint32_t)a * 73856093u ^ (uint32_t)b * 19349663u); };
    x = x * x * (3 - 2 * x); y = y * y * (3 - 2 * y);
    return Lerp(Lerp(h(ix, iy), h(ix + 1, iy), x), Lerp(h(ix, iy + 1), h(ix + 1, iy + 1), x), y);
}
Pts smooth(const Pts& p, bool closed, int n) {
    int m = (int)p.size(); Pts o;
    if (m < 3) return p;
    auto at = [&](int i) { return closed ? p[(i % m + m) % m] : p[std::clamp(i, 0, m - 1)]; };
    for (int i = 0; i < (closed ? m : m - 1); i++) {
        V2 a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
        for (int k = 0; k < n; k++) {
            float t = (float)k / n, t2 = t * t, t3 = t2 * t;
            auto f = [&](float A, float B, float C, float D) { return .5f * (2 * B + (C - A) * t + (2 * A - 5 * B + 4 * C - D) * t2 + (3 * B - A - 3 * C + D) * t3); };
            o.push_back({f(a.x, b.x, c.x, d.x), f(a.y, b.y, c.y, d.y)});
        }
    }
    if (!closed) o.push_back(p.back());
    return o;
}
Pts bezier(V2 a, V2 b, V2 c, V2 d, int n) {
    Pts o;
    for (int k = 0; k <= n; k++) {
        float t = (float)k / n, s = 1 - t, A = s * s * s, B = 3 * s * s * t, C = 3 * s * t * t, D = t * t * t;
        o.push_back({A * a.x + B * b.x + C * c.x + D * d.x, A * a.y + B * b.y + C * c.y + D * d.y});
    }
    return o;
}
Pts arc(V2 c, float rx, float ry, float d0, float d1, int n) {
    Pts o;
    for (int k = 0; k <= n; k++) { float a = (d0 + (d1 - d0) * k / n) * DEG2RAD; o.push_back({c.x + rx * cosf(a), c.y + ry * sinf(a)}); }
    return o;
}
Pts wobble(Pts p, float amp, float freq, uint32_t seed) {
    float s = seed * 7.31f;
    for (auto& v : p) v = {v.x + (vnoise(v.x * freq + s, v.y * freq) - .5f) * 2 * amp, v.y + (vnoise(v.x * freq, v.y * freq + s + 40) - .5f) * 2 * amp};
    return p;
}
Pts resample(const Pts& p, float step) {
    Pts o; if (p.empty()) return o;
    for (size_t k = 0; k + 1 < p.size(); k++) {
        int n = std::max(1, (int)ceilf(Vector2Distance(p[k], p[k + 1]) / step));
        for (int i = 0; i < n; i++) o.push_back(Vector2Lerp(p[k], p[k + 1], (float)i / n));
    }
    o.push_back(p.back());
    return o;
}
static float area(const Pts& p) {
    float a = 0;
    for (size_t k = 0, n = p.size(); k < n; k++) { V2 q = p[k], r = p[(k + 1) % n]; a += q.x * r.y - r.x * q.y; }
    return a;
}
Path& Path::poly(Pts p) { if (area(p) < 0) std::reverse(p.begin(), p.end()); c.push_back(std::move(p)); return *this; }
Path& Path::hole(Pts p) { if (area(p) > 0) std::reverse(p.begin(), p.end()); c.push_back(std::move(p)); return *this; }
Path& Path::rect(float x, float y, float w, float h) { return poly({{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}}); }
Path& Path::ellipse(V2 o, float rx, float ry, int n) { Pts p = arc(o, rx, ry, 0, 360, n); p.pop_back(); return poly(p); }
Path& Path::ring(V2 o, float r, float w, int n) {
    ellipse(o, r + w / 2, r + w / 2, n);
    if (r > w / 2) { Pts p = arc(o, r - w / 2, r - w / 2, 0, 360, n); p.pop_back(); hole(p); }
    return *this;
}
Path& Path::line(const Pts& p, float w, float w0, float w1) {
    size_t n = p.size(); if (n < 2) return *this;
    if (w0 < 0) w0 = w; if (w1 < 0) w1 = w;
    std::vector<float> s(n);
    for (size_t k = 1; k < n; k++) s[k] = s[k - 1] + Vector2Distance(p[k], p[k - 1]);
    float L = std::max(s[n - 1], 1e-6f);
    Pts l(n), r(n);
    for (size_t k = 0; k < n; k++) {
        V2 a = p[k ? k - 1 : 0], b = p[k + 1 < n ? k + 1 : n - 1];
        V2 t = Vector2Normalize(b - a), m{-t.y, t.x};
        float u = s[k] / L, ww = u < .5f ? Lerp(w0, w, sinf(u * PI)) : Lerp(w1, w, sinf(u * PI));
        if (k && k + 1 < n) {   // mitre so the width stays even round corners
            V2 q = Vector2Normalize(p[k] - p[k - 1]); float c = fabsf(q.x * t.x + q.y * t.y); ww /= std::max(c, .5f);
        }
        l[k] = p[k] + m * (ww / 2); r[k] = p[k] - m * (ww / 2);
    }
    for (size_t k = 0; k + 1 < n; k++) poly({l[k], l[k + 1], r[k + 1], r[k]});
    return *this;
}
Path& Path::nib(const Pts& p, float ang, float w, float t) {
    V2 u{cosf(ang) * w / 2, sinf(ang) * w / 2}, v{-sinf(ang) * t / 2, cosf(ang) * t / 2};
    V2 q[4] = {u + v, v - u, V2{} - u - v, u - v};
    for (size_t k = 0; k + 1 < std::max<size_t>(p.size(), 2); k++) {
        V2 a = p[k], b = p[std::min(k + 1, p.size() - 1)];
        Pts s; for (V2 o : q) { s.push_back(a + o); s.push_back(b + o); }
        std::sort(s.begin(), s.end(), [](V2 x, V2 y) { return x.x < y.x || (x.x == y.x && x.y < y.y); });
        Pts h(16); int m = 0;
        auto cr = [](V2 o, V2 a, V2 b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
        for (int i = 0; i < 8; i++) { while (m >= 2 && cr(h[m - 2], h[m - 1], s[i]) <= 0) m--; h[m++] = s[i]; }
        for (int i = 6, lo = m + 1; i >= 0; i--) { while (m >= lo && cr(h[m - 2], h[m - 1], s[i]) <= 0) m--; h[m++] = s[i]; }
        h.resize(m - 1); poly(h);
    }
    return *this;
}
Path& Path::add(const Path& o, const Aff& t) {
    bool flip = t.a * t.d - t.b * t.c < 0;
    for (auto p : o.c) { for (auto& v : p) v = t.ap(v); if (flip) std::reverse(p.begin(), p.end()); c.push_back(std::move(p)); }
    return *this;
}
void Path::bounds(V2& lo, V2& hi) const {
    lo = {1e9f, 1e9f}; hi = {-1e9f, -1e9f};
    for (auto& p : c) for (V2 v : p) { lo = {std::min(lo.x, v.x), std::min(lo.y, v.y)}; hi = {std::max(hi.x, v.x), std::max(hi.y, v.y)}; }
}

void rasterize(const Path& p, const Aff& t, int w, int h, int ss, const RowFn& row) {
    struct Edge { float x0, k, y0, y1; int d; };
    static thread_local std::vector<Edge> es; es.clear();
    float ymin = 1e9f, ymax = -1e9f;
    for (auto& c : p.c) for (size_t i = 0, n = c.size(); i < n; i++) {
        V2 a = t.ap(c[i]), b = t.ap(c[i + 1 < n ? i + 1 : 0]);
        if (a.y == b.y) continue;
        int d = 1; if (a.y > b.y) { std::swap(a, b); d = -1; }
        if (b.y < 0 || a.y > h) continue;
        ymin = std::min(ymin, a.y); ymax = std::max(ymax, b.y);
        es.push_back({a.x, (b.x - a.x) / (b.y - a.y), a.y, b.y, d});
    }
    if (es.empty()) return;
    std::sort(es.begin(), es.end(), [](const Edge& a, const Edge& b) { return a.y0 < b.y0; });
    std::vector<int> act; std::vector<std::pair<float, int>> xs;
    std::vector<float> cov(w + 2), dif(w + 2);
    size_t nx = 0; const float q = 1.f / ss;
    for (int y = std::max(0, (int)floorf(ymin)); y < std::min(h, (int)ceilf(ymax)); y++) {
        int lo = w, hi = -1;
        for (int k = 0; k < ss; k++) {
            float sy = y + (k + .5f) * q;
            while (nx < es.size() && es[nx].y0 <= sy) act.push_back((int)nx++);
            xs.clear();
            for (size_t i = 0; i < act.size();) {
                const Edge& e = es[act[i]];
                if (e.y1 <= sy) { act[i] = act.back(); act.pop_back(); continue; }
                xs.push_back({e.x0 + (sy - e.y0) * e.k, e.d}); i++;
            }
            std::sort(xs.begin(), xs.end(), [](auto& a, auto& b) { return a.first < b.first; });
            int wn = 0; float start = 0;
            for (auto& [x, d] : xs) {
                int was = wn; wn += d;
                if (!was && wn) start = x;
                else if (was && !wn) {
                    float a = std::clamp(start, 0.f, (float)w), b = std::clamp(x, 0.f, (float)w);
                    if (b <= a) continue;
                    int ia = (int)a, ib = (int)b;
                    lo = std::min(lo, ia); hi = std::max(hi, std::min(ib, w - 1));
                    if (ia == ib) cov[ia] += (b - a) * q;
                    else { cov[ia] += (ia + 1 - a) * q; cov[ib] += (b - ib) * q; dif[ia + 1] += q; dif[ib] -= q; }
                }
            }
        }
        if (hi < lo) continue;
        float run = 0;
        for (int x = lo; x <= hi + 1; x++) { run += dif[x]; dif[x] = 0; cov[x] = std::min(1.f, cov[x] + run); }
        row(y, lo, hi + 1, cov.data());
        std::fill(cov.begin() + lo, cov.begin() + hi + 2, 0.f);
    }
}

void Canvas::blend(int x, int y, Color c, float cov) {
    size_t i = (size_t)y * w + x;
    if (!clip.empty()) cov *= clip[i] / 255.f;
    float a = cov * c.a / 255.f; if (a <= .002f) return;
    uint8_t* d = &px[i * 4];
    float da = d[3] / 255.f, oa = a + da * (1 - a), k = a / oa;
    d[0] = (uint8_t)(d[0] + (c.r - d[0]) * k + .5f); d[1] = (uint8_t)(d[1] + (c.g - d[1]) * k + .5f); d[2] = (uint8_t)(d[2] + (c.b - d[2]) * k + .5f);
    d[3] = (uint8_t)(oa * 255 + .5f);
}
Canvas& Canvas::fill(const Path& p, Color c) {
    rasterize(p, T, w, h, ss, [&](int y, int x0, int x1, const float* cov) { for (int x = x0; x < x1; x++) if (cov[x] > 0) blend(x, y, c, cov[x]); });
    return *this;
}
Canvas& Canvas::fillFn(const Path& p, const std::function<Color(V2)>& f) {
    Aff inv = T.inverse();
    rasterize(p, T, w, h, ss, [&](int y, int x0, int x1, const float* cov) {
        for (int x = x0; x < x1; x++) if (cov[x] > 0) blend(x, y, f(inv.ap({x + .5f, y + .5f})), cov[x]);
    });
    return *this;
}
Canvas& Canvas::hatch(const Path& p, Color ink, float ang, float sp, const std::function<float(V2)>& tone, float wob) {
    float c = cosf(ang), s = sinf(ang), aa = ps() / sp;
    return fillFn(p, [&](V2 q) {
        float u = (q.x * c + q.y * s) / sp, v = (-q.x * s + q.y * c) / sp;
        v += (vnoise(u * .22f, v * .5f) - .5f) * 2 * wob;
        float tn = tone(q);
        if (tn <= .02f) return Color{ink.r, ink.g, ink.b, 0};
        float d = fabsf(v - floorf(v) - .5f) * 2;               // 0 centre of a line, 1 between lines
        float k = saturate((tn - d) / (2 * aa) + .5f);
        return Color{ink.r, ink.g, ink.b, (uint8_t)(ink.a * k)};
    });
}
void Canvas::setClip(const Path& p) {
    std::vector<uint8_t> m((size_t)w * h);
    rasterize(p, T, w, h, ss, [&](int y, int x0, int x1, const float* cov) { for (int x = x0; x < x1; x++) m[(size_t)y * w + x] = (uint8_t)(cov[x] * 255); });
    clip = std::move(m);
}
void Canvas::erase(const Path& p) {
    rasterize(p, T, w, h, ss, [&](int y, int x0, int x1, const float* cov) {
        for (int x = x0; x < x1; x++) { uint8_t& a = px[((size_t)y * w + x) * 4 + 3]; a = (uint8_t)(a * (1 - cov[x])); }
    });
}
void Canvas::halo(float r, Color c) {
    int R = (int)ceilf(r) + 1;
    struct O { int x, y; float k; }; std::vector<O> os;
    for (int y = -R; y <= R; y++) for (int x = -R; x <= R; x++) { float k = saturate(r + .5f - sqrtf((float)(x * x + y * y))); if (k > 0) os.push_back({x, y, k}); }
    std::vector<uint8_t> m((size_t)w * h);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        uint8_t a = px[((size_t)y * w + x) * 4 + 3]; if (a < 8) continue;
        // interior pixels cannot extend the border beyond their neighbours
        if (a == 255 && x && y && x < w - 1 && y < h - 1 && px[((size_t)y * w + x - 1) * 4 + 3] == 255 && px[((size_t)y * w + x + 1) * 4 + 3] == 255 &&
            px[((size_t)(y - 1) * w + x) * 4 + 3] == 255 && px[((size_t)(y + 1) * w + x) * 4 + 3] == 255) { m[(size_t)y * w + x] = 255; continue; }
        for (auto& o : os) {
            int X = x + o.x, Y = y + o.y; if (X < 0 || Y < 0 || X >= w || Y >= h) continue;
            uint8_t& d = m[(size_t)Y * w + X]; d = std::max(d, (uint8_t)(a * o.k));
        }
    }
    for (size_t i = 0; i < m.size(); i++) {
        uint8_t* d = &px[i * 4]; float a = d[3] / 255.f, b = m[i] / 255.f * c.a / 255.f, o = a + b * (1 - a);
        if (o <= 0) continue;
        d[0] = (uint8_t)((d[0] * a + c.r * b * (1 - a)) / o); d[1] = (uint8_t)((d[1] * a + c.g * b * (1 - a)) / o);
        d[2] = (uint8_t)((d[2] * a + c.b * b * (1 - a)) / o); d[3] = (uint8_t)(o * 255);
    }
}
}  // namespace ui
