#pragma once
// CPU vector rasteriser behind every glyph, ornament and icon in the UI. Pure code: no raylib calls, usable headless.
#include <cstdint>
#include <functional>
#include <vector>
#include "core/vec.h"

namespace ui {
using V2 = Vector2;
using Pts = std::vector<V2>;

struct Aff {   // x' = a x + c y + e,  y' = b x + d y + f
    float a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;
    V2 ap(V2 p) const { return {a * p.x + c * p.y + e, b * p.x + d * p.y + f}; }
    Aff operator*(const Aff& o) const {   // apply o first
        return {a * o.a + c * o.b, b * o.a + d * o.b, a * o.c + c * o.d, b * o.c + d * o.d, a * o.e + c * o.f + e, b * o.e + d * o.f + f};
    }
    float scale() const { return sqrtf(fabsf(a * d - b * c)); }
    static Aff move(float x, float y) { return {1, 0, 0, 1, x, y}; }
    static Aff scl(float x, float y) { return {x, 0, 0, y, 0, 0}; }
    static Aff rot(float r) { return {cosf(r), sinf(r), -sinf(r), cosf(r), 0, 0}; }
    Aff inverse() const;
};

float vnoise(float x, float y);                       // smooth value noise 0..1
float hash1(uint32_t n);                              // 0..1
Pts smooth(const Pts& p, bool closed, int n = 8);     // Catmull-Rom through the points
Pts bezier(V2 a, V2 b, V2 c, V2 d, int n = 16);
Pts arc(V2 c, float rx, float ry, float deg0, float deg1, int n = 24);
Pts wobble(Pts p, float amp, float freq, uint32_t seed);  // hand-cut irregularity
Pts resample(const Pts& p, float step);

// Set of closed contours, filled non-zero. Solid shapes are normalised to one orientation, holes to the other,
// so overlapping strokes simply merge.
struct Path {
    std::vector<Pts> c;
    Path& poly(Pts p);
    Path& hole(Pts p);
    Path& rect(float x, float y, float w, float h);
    Path& ellipse(V2 o, float rx, float ry, int n = 40);
    Path& ring(V2 o, float r, float w, int n = 48);
    // Burin line: width w in the middle, w0/w1 at the ends
    Path& line(const Pts& p, float w, float w0 = -1, float w1 = -1);
    // Broad-nib pen held at a fixed angle
    Path& nib(const Pts& p, float ang, float w, float t);
    Path& add(const Path& o, const Aff& t = {});
    void bounds(V2& lo, V2& hi) const;
};

using RowFn = std::function<void(int y, int x0, int x1, const float* cov)>;
void rasterize(const Path& p, const Aff& t, int w, int h, int ss, const RowFn& row);

inline Color mixCol(Color a, Color b, float t) {
    t = saturate(t);
    return {(uint8_t)(a.r + (b.r - a.r) * t), (uint8_t)(a.g + (b.g - a.g) * t), (uint8_t)(a.b + (b.b - a.b) * t), (uint8_t)(a.a + (b.a - a.a) * t)};
}
inline Color alpha(Color c, float a) { c.a = (uint8_t)(c.a * saturate(a)); return c; }

// RGBA picture (straight alpha) with a current transform and an optional clip.
struct Canvas {
    int w, h;
    std::vector<uint8_t> px;
    Aff T;
    std::vector<uint8_t> clip;
    int ss = 5;
    Canvas(int w, int h) : w(w), h(h), px((size_t)w * h * 4) {}
    void blend(int x, int y, Color c, float cov);
    Canvas& fill(const Path& p, Color c);
    Canvas& fillFn(const Path& p, const std::function<Color(V2)>& f);   // f gets the point in user space
    // Parallel engraved lines; tone(p) 0 = blank .. 1 = solid
    Canvas& hatch(const Path& p, Color ink, float ang, float spacing, const std::function<float(V2)>& tone, float wob = .25f);
    void setClip(const Path& p);
    void clearClip() { clip.clear(); }
    void erase(const Path& p);
    void halo(float r, Color c);   // paint a soft-edged border of colour c behind everything drawn so far
    float ps() const { return 1 / std::max(1e-6f, T.scale()); }   // one pixel in user units
};
}  // namespace ui
