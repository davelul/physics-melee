#include "ui/draw.h"
#include "rlgl.h"
#include "rogue/items.h"

namespace ui {
float easeOut(float t) { t = 1 - saturate(t); return 1 - t * t * t; }
float easeBack(float t) { t = saturate(t) - 1; return 1 + 2.2f * t * t * t + 1.2f * t * t; }
uint64_t key(const char* tag, uint64_t a, uint64_t b, uint64_t c) {
    uint64_t h = 14695981039346656037ull; auto mix = [&](uint64_t v) { h = (h ^ v) * 1099511628211ull; h ^= h >> 29; };
    while (*tag) mix((uint8_t)*tag++);
    mix(a); mix(b); mix(c); return h;
}
constexpr int PAGE = 2048;

Gfx::Gfx() {
    Image im = GenImageColor(4, 4, WHITE); whiteTex = LoadTextureFromImage(im); UnloadImage(im);
}
Gfx::~Gfx() {
    if (!IsWindowReady()) return;      // textures died with the GL context
    for (auto& p : pages) UnloadTexture(p);
    for (auto& [k, v] : arts) UnloadTexture(v.t);
    UnloadTexture(whiteTex);
}
void Gfx::beginFrame(float d) {
    dt = d; time += d; frame++; budget = GetTime() + .005;
    rlDrawRenderBatchActive(); rlDisableBackfaceCulling(); rlDisableDepthTest();
    const size_t cap = 160u << 20;
    if (frame % 30 == 0) for (auto i = arts.begin(); i != arts.end();) {
        int idle = frame - i->second.seen;
        if (idle > 3600 || (artBytes > cap && idle > 120)) { artBytes -= (size_t)i->second.t.width * i->second.t.height * 4; UnloadTexture(i->second.t); i = arts.erase(i); } else ++i;
    }
}
void Gfx::endFrame() { rlDrawRenderBatchActive(); rlSetTexture(0); rlEnableBackfaceCulling(); }

const Gfx::Slot* Gfx::glyph(Face f, int g, int px, int halo) {
    uint64_t k = (uint64_t)(g + 1) | (uint64_t)px << 16 | (uint64_t)halo << 32 | (uint64_t)f << 40;
    auto it = slots.find(k); if (it != slots.end()) return &it->second;
    float s = px / 1000.f; V2 lo{0, 0}, hi{400, 700};
    if (g >= 0) glyphPath(f, g).bounds(lo, hi);
    int pad = halo + 1, ox = (int)floorf(lo.x * s) - pad, oy = (int)floorf(-hi.y * s) - pad;
    int w = (int)ceilf(hi.x * s) + pad - ox, h = (int)ceilf(-lo.y * s) + pad - oy;
    if (w >= PAGE || h >= PAGE) return nullptr;
    Canvas c(w, h); c.ss = px < 42 ? 16 : 7; c.T = {s, 0, 0, -s, (float)-ox, (float)-oy};
    if (g >= 0) c.fill(glyphPath(f, g), WHITE); else c.fill(Path().rect(40, 0, 320, 660).hole({{90, 50}, {310, 50}, {310, 610}, {90, 610}}), WHITE);
    if (halo) c.halo((float)halo, WHITE);
    if (cx + w + 1 > PAGE) { cx = 0; cy += rowH + 1; rowH = 0; }
    if (pages.empty() || cy + h + 1 > PAGE) {
        if (pages.size() >= 5) {       // start over; everything already queued must be drawn first
            rlDrawRenderBatchActive(); for (auto& p : pages) UnloadTexture(p); pages.clear(); slots.clear();
        }
        Image im{MemAlloc(PAGE * PAGE * 2), PAGE, PAGE, 1, PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA};
        Texture2D t = LoadTextureFromImage(im); UnloadImage(im); SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
        pages.push_back(t); cx = cy = rowH = 0;
    }
    std::vector<uint8_t> ga((size_t)w * h * 2);
    for (size_t i = 0; i < (size_t)w * h; i++) { ga[i * 2] = 255; ga[i * 2 + 1] = c.px[i * 4 + 3]; }
    UpdateTextureRec(pages.back(), {(float)cx, (float)cy, (float)w, (float)h}, ga.data());
    Slot q{(int)pages.size() - 1, (short)cx, (short)cy, (short)w, (short)h, (short)ox, (short)oy};
    cx += w + 1; rowH = std::max(rowH, h);
    return &(slots[k] = q);
}
void Gfx::text(Face f, int px, float x, float y, const std::string& s, Color col, int halo, Color hc) {
    if (!col.a) return;
    x = roundf(x); y = roundf(y);
    auto run = layout(f, (float)px, s);
    for (int pass = halo ? 0 : 1; pass < 2; pass++) for (auto& p : run) {
        const Slot* q = glyph(f, p.glyph, px, pass ? 0 : halo); if (!q) continue;
        float X = x + roundf(p.x) + q->ox, Y = y + q->oy;
        DrawTextureRec(pages[q->page], {(float)q->x, (float)q->y, (float)q->w, (float)q->h}, {X, Y}, pass ? col : alpha(hc, col.a / 255.f));
    }
}
Texture2D Gfx::art(uint64_t k, int w, int h, const std::function<void(Canvas&)>& draw, bool lazy, bool repeat) {
    w = std::clamp(w, 1, 4096); h = std::clamp(h, 1, 4096);
    k = key("sz", k, (uint64_t)w << 16 | h);
    auto it = arts.find(k);
    if (it != arts.end()) { it->second.seen = frame; return it->second.t; }
    if (lazy && GetTime() > budget) return {};
    Canvas c(w, h); if (w < 90) c.ss = 8;
    draw(c);
    // Bleed colour into transparent texels so bilinear filtering has no dark fringe
    for (size_t i = 0; i < (size_t)w * h; i++) if (!c.px[i * 4 + 3]) { c.px[i * 4] = INK.r; c.px[i * 4 + 1] = INK.g; c.px[i * 4 + 2] = INK.b; }
    Image im{c.px.data(), w, h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    Texture2D t = LoadTextureFromImage(im); SetTextureFilter(t, TEXTURE_FILTER_BILINEAR); SetTextureWrap(t, repeat ? TEXTURE_WRAP_REPEAT : TEXTURE_WRAP_CLAMP);
    artBytes += (size_t)w * h * 4; arts[k] = {t, frame};
    return t;
}
void Gfx::quad(Texture2D t, const V2 p[4], const V2 uv[4], Color c) {
    rlCheckRenderBatchLimit(4); rlSetTexture(t.id); rlBegin(RL_QUADS); rlColor4ub(c.r, c.g, c.b, c.a); rlNormal3f(0, 0, 1);
    for (int k : {0, 3, 2, 1}) { rlTexCoord2f(uv[k].x, uv[k].y); rlVertex2f(p[k].x, p[k].y); }
    rlEnd(); rlSetTexture(0);
}
void Gfx::poly(Texture2D t, const Pts& p, const Pts& uv, Color c) {
    for (size_t k = 1; k + 1 < p.size(); k += 2) {
        size_t m = std::min(k + 2, p.size() - 1);
        V2 q[4] = {p[0], p[k], p[k + 1], p[m]}, u[4] = {uv[0], uv[k], uv[k + 1], uv[m]}; quad(t, q, u, c);
    }
}
void Gfx::strip(const Pts& p, const std::vector<float>& w, Color c) {
    size_t n = p.size(); if (n < 2 || !c.a) return;
    std::vector<V2> m(n);
    for (size_t k = 0; k < n; k++) { V2 t = Vector2Normalize(p[std::min(k + 1, n - 1)] - p[k ? k - 1 : 0]); m[k] = {-t.y, t.x}; }
    rlSetTexture(whiteTex.id);
    for (size_t k = 0; k + 1 < n; k++) {
        rlCheckRenderBatchLimit(12); rlBegin(RL_QUADS); rlTexCoord2f(.5f, .5f);
        auto v = [&](size_t i, float o, float a) { V2 q = p[i] + m[i] * o; rlColor4ub(c.r, c.g, c.b, (uint8_t)(c.a * a)); rlVertex2f(q.x, q.y); };
        float a = w[k] / 2, b = w[k + 1] / 2, ka = saturate(w[k]), kb = saturate(w[k + 1]);   // thinner than a pixel: fade instead
        float ai = std::max(0.f, a - .5f), bi = std::max(0.f, b - .5f), ao = ai + 1, bo = bi + 1;
        v(k, -ai, ka); v(k + 1, -bi, kb); v(k + 1, bi, kb); v(k, ai, ka);
        v(k, ai, ka); v(k + 1, bi, kb); v(k + 1, bo, 0); v(k, ao, 0);
        v(k, -ao, 0); v(k + 1, -bo, 0); v(k + 1, -bi, kb); v(k, -ai, ka);
        rlEnd();
    }
    rlSetTexture(0);
}
void Gfx::disc(V2 o, float r, Color c) {
    int n = std::clamp((int)(r * 1.6f) + 10, 12, 72); rlSetTexture(whiteTex.id);
    float in = std::max(0.f, r - .5f), out = in + 1;
    for (int k = 0; k < n; k++) {
        float a = k * 2 * PI / n, b = (k + 1) * 2 * PI / n; V2 u{cosf(a), sinf(a)}, v{cosf(b), sinf(b)};
        rlCheckRenderBatchLimit(8); rlBegin(RL_QUADS); rlTexCoord2f(.5f, .5f); rlColor4ub(c.r, c.g, c.b, c.a);
        rlVertex2f(o.x, o.y); rlVertex2f(o.x + v.x * in, o.y + v.y * in); rlVertex2f(o.x + u.x * in, o.y + u.y * in); rlVertex2f(o.x, o.y);
        rlVertex2f(o.x + u.x * in, o.y + u.y * in); rlVertex2f(o.x + v.x * in, o.y + v.y * in); rlColor4ub(c.r, c.g, c.b, 0); rlVertex2f(o.x + v.x * out, o.y + v.y * out); rlVertex2f(o.x + u.x * out, o.y + u.y * out);
        rlEnd();
    }
    rlSetTexture(0);
}

// ------------------------------------------------------------------ Dc
float Dc::text(Face f, float size, V2 p, const std::string& s, Color col, Align al_, float halo, Color hc) const {
    int fp = fpx(size); float w = al_ == AL_LEFT && !halo ? 0 : measure(f, (float)fp, s);
    float x = ox + p.x * S - (al_ == AL_CENTER ? w / 2 : al_ == AL_RIGHT ? w : 0);
    g->text(f, fp, x, oy + p.y * S, s, al(col), halo ? std::max(1, (int)lroundf(halo * S)) : 0, hc);
    return w / S;
}
float Dc::fit(Face f, float size, V2 p, float maxW, const std::string& s, Color col, Align al_, float halo, Color hc) const {
    float w = textW(f, size, s); if (w > maxW) size = std::max(size * maxW / w, 13 / S);
    if (w > maxW && size <= 13 / S + .01f && textW(f, size, s) > maxW * 1.02f) {
        auto u = utf8(s); std::string q; do { u.pop_back(); q.clear(); for (char32_t c : u) q += utf8enc(c); q += "…"; } while (u.size() > 1 && textW(f, size, q) > maxW);
        text(f, size, p, q, col, al_, halo, hc); return size;
    }
    text(f, size, p, s, col, al_, halo, hc); return size;
}
float Dc::para(Face f, float size, V2 p, float w, const std::string& s, Color col, Align al_, int maxLines, float halo) const {
    auto ls = wrap(f, (float)fpx(size), s, w * S); float lh = fpx(size) * LINE / S;
    if ((int)ls.size() > maxLines) { ls.resize(maxLines); while (!ls.back().empty() && textW(f, size, ls.back() + "…") > w) { auto u = utf8(ls.back()); u.pop_back(); ls.back().clear(); for (char32_t c : u) ls.back() += utf8enc(c); } ls.back() += "…"; }
    for (auto& l : ls) { text(f, size, p, l, col, al_, halo); p.y += lh; }
    return p.y;
}
void Dc::tex(Texture2D t, Rectangle r, Color tint, float rot) const {
    if (!t.id) return;
    Rectangle q = px(r); DrawTexturePro(t, {0, 0, (float)t.width, (float)t.height}, {q.x + q.width / 2, q.y + q.height / 2, q.width, q.height}, {q.width / 2, q.height / 2}, rot * RAD2DEG, al(tint));
}
void Dc::art(uint64_t k, Rectangle r, const std::function<void(Canvas&)>& draw, Color tint, float rot, float scale, bool lazy) const {
    int w = std::max(1, (int)lroundf(r.width * S)), h = std::max(1, (int)lroundf(r.height * S));
    Texture2D t = g->art(k, w, h, draw, lazy); if (!t.id) return;
    V2 c = px(V2{r.x + r.width / 2, r.y + r.height / 2}); float W2 = w * scale, H2 = h * scale;
    if (rot == 0 && scale == 1) DrawTexture(t, (int)lroundf(c.x - w / 2.f), (int)lroundf(c.y - h / 2.f), al(tint));   // texel-exact
    else DrawTexturePro(t, {0, 0, (float)w, (float)h}, {c.x, c.y, W2, H2}, {W2 / 2, H2 / 2}, rot * RAD2DEG, al(tint));
}
void Dc::emblem(uint64_t k, V2 c, float size, const std::function<void(Canvas&)>& draw, Color tint, float rot, float scale, bool lazy) const {
    art(k, {c.x - size / 2, c.y - size / 2, size, size}, [&](Canvas& cv) { Canvas e = emblemCanvas(cv.w); draw(e); cv.px = std::move(e.px); }, tint, rot, scale, lazy);
}
void Dc::motif(Motif m, V2 c, float size, Color tint, float rot, float scale) const { emblem(key("motif", m), c, size, [&](Canvas& e) { drawMotif(e, m); }, tint, rot, scale); }
void Dc::item(uint8_t kind, uint16_t id, V2 c, float size, Color tint, float scale, float halo) const {
    emblem(key("item", kind, id, (uint64_t)(halo * 10)), c, size, [&](Canvas& e) { drawItem(e, kind, id); if (halo) e.halo(halo * S, PAPER_LT); }, tint, 0, scale, true);
}
void Dc::weapon(uint16_t def, V2 c, float size, float ang, Color tint, float halo) const {
    emblem(key("weap", def, (uint64_t)(int64_t)(ang * 100), (uint64_t)(halo * 10)), c, size, [&](Canvas& e) { drawWeapon(e, def, ang); if (halo) e.halo(halo * S, PAPER_LT); }, tint, 0, 1, true);
}
void Dc::weaponTurned(uint16_t def, V2 c, float size, float rot, Color tint) const { emblem(key("weap", def), c, size, [&](Canvas& e) { drawWeapon(e, def, 0); }, tint, rot + 1e-4f, 1, true); }
void Dc::relic(uint16_t id, V2 c, float size, Color tint) const { item(IK_RELIC, id, c, size, tint); }
void Dc::rect(Rectangle r, Color c) const { DrawRectangleRec(px(r), al(c)); }
void Dc::line(V2 a_, V2 b, float w, Color c) const { g->strip({px(a_), px(b)}, {w * S, w * S}, al(c)); }
void Dc::curve(const Pts& p, float w, Color c, float w0, float w1) const {
    if (w0 < 0) w0 = w; if (w1 < 0) w1 = w;
    Pts q; std::vector<float> ws; size_t n = p.size();
    for (size_t k = 0; k < n; k++) { float u = n > 1 ? (float)k / (n - 1) : 0, s = sinf(u * PI); q.push_back(px(p[k])); ws.push_back(S * (u < .5f ? Lerp(w0, w, s) : Lerp(w1, w, s))); }
    g->strip(q, ws, al(c));
}
void Dc::disc(V2 o, float r, Color c) const { g->disc(px(o), r * S, al(c)); }
void Dc::ring(V2 o, float r, float w, Color c, float d0, float d1) const {
    int n = std::clamp((int)(r * S * fabsf(d1 - d0) / 360) + 6, 6, 96); Pts p = arc(o, r, r, d0, d1, n); curve(p, w, c);
}
void Dc::paper() const {
    Texture2D t = g->art(key("papertile"), 512, 512, drawPaperTile, false, true);
    Rectangle r = px(Rectangle{0, 0, W, H}); float k = 1 / (512 * std::max(1.f, S));
    V2 p[4] = {{r.x, r.y}, {r.x + r.width, r.y}, {r.x + r.width, r.y + r.height}, {r.x, r.y + r.height}}, uv[4];
    for (int i = 0; i < 4; i++) uv[i] = p[i] * k;
    g->quad(t, p, uv, al(WHITE));
}
void Dc::sheet(Rectangle r, uint32_t seed) const {
    float M = sheetMargin(); Rectangle o{r.x - M, r.y - M, r.width + 2 * M, r.height + 2 * M};
    float w = o.width * S, h = o.height * S, k = std::min(1.f, sqrtf(1.4e6f / (w * h)));
    Texture2D t = g->art(key("sheet", seed), (int)(w * k), (int)(h * k), [&](Canvas& c) { drawSheet(c, S * k, seed); });
    tex(t, o);
}
void Dc::frame(Rectangle r, int style, float cs, Color tint) const {
    cs = std::min({cs, r.width / 2, r.height / 2});
    int n = std::max(8, (int)lroundf(cs * S)); bool mono = tint.r != 255 || tint.g != 255;    // tinted frames are cut from plain white
    Texture2D t = g->art(key("fcorner", style, mono), n, n, [&](Canvas& c) { drawFrameCorner(c, style); if (mono) for (size_t i = 0; i < c.px.size(); i++) if (i % 4 != 3) c.px[i] = 255; });
    Rectangle q = px(r); q = {roundf(q.x), roundf(q.y), roundf(q.width), roundf(q.height)};
    float x0 = q.x, y0 = q.y, x1 = q.x + q.width, y1 = q.y + q.height, c = (float)n; Color k = al(tint);
    const V2 uv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    V2 a_[4] = {{x0, y0}, {x0 + c, y0}, {x0 + c, y0 + c}, {x0, y0 + c}}, b[4] = {{x1, y0}, {x1 - c, y0}, {x1 - c, y0 + c}, {x1, y0 + c}};
    V2 d[4] = {{x1, y1}, {x1 - c, y1}, {x1 - c, y1 - c}, {x1, y1 - c}}, e[4] = {{x0, y1}, {x0 + c, y1}, {x0 + c, y1 - c}, {x0, y1 - c}};
    for (auto* p : {a_, b, d, e}) g->quad(t, p, uv, k);
    // the straight parts repeat the last texel column of the corner, so the rules always line up
    const V2 ue[4] = {{1 - .5f / n, 0}, {1 - .5f / n, 0}, {1 - .5f / n, 1}, {1 - .5f / n, 1}}, vt[4] = {{0, 1 - .5f / n}, {1, 1 - .5f / n}, {1, 1 - .5f / n}, {0, 1 - .5f / n}};
    if (x1 - x0 > 2 * c) { V2 t0[4] = {{x0 + c, y0}, {x1 - c, y0}, {x1 - c, y0 + c}, {x0 + c, y0 + c}}, b0[4] = {{x0 + c, y1}, {x1 - c, y1}, {x1 - c, y1 - c}, {x0 + c, y1 - c}}; g->quad(t, t0, ue, k); g->quad(t, b0, ue, k); }
    if (y1 - y0 > 2 * c) { V2 l0[4] = {{x0, y0 + c}, {x0 + c, y0 + c}, {x0 + c, y1 - c}, {x0, y1 - c}}, r0[4] = {{x1, y0 + c}, {x1 - c, y0 + c}, {x1 - c, y1 - c}, {x1, y1 - c}}; g->quad(t, l0, vt, k); g->quad(t, r0, vt, k); }
}
void Dc::border(float b) const {
    int h = std::max(12, (int)lroundf(b * S)); Texture2D t = g->art(key("vine"), h * 4, h, drawVineTile, false, true), c = g->art(key("vcorner"), h, h, drawCorner);
    float x0 = ox, y0 = oy, x1 = ox + W * S, y1 = oy + H * S, n = (float)h;
    float ru = std::max(1.f, roundf((x1 - x0 - 2 * n) / (4 * n))), rv = std::max(1.f, roundf((y1 - y0 - 2 * n) / (4 * n))); Color k = al(WHITE);
    V2 T_[4] = {{x0 + n, y0}, {x1 - n, y0}, {x1 - n, y0 + n}, {x0 + n, y0 + n}}, B[4] = {{x1 - n, y1}, {x0 + n, y1}, {x0 + n, y1 - n}, {x1 - n, y1 - n}};
    V2 L[4] = {{x0, y1 - n}, {x0, y0 + n}, {x0 + n, y0 + n}, {x0 + n, y1 - n}}, R[4] = {{x1, y0 + n}, {x1, y1 - n}, {x1 - n, y1 - n}, {x1 - n, y0 + n}};
    V2 uh[4] = {{0, 0}, {ru, 0}, {ru, 1}, {0, 1}}, uv[4] = {{0, 0}, {rv, 0}, {rv, 1}, {0, 1}};
    g->quad(t, T_, uh, k); g->quad(t, B, uh, k); g->quad(t, L, uv, k); g->quad(t, R, uv, k);
    for (float x : {x0, x1 - n}) for (float y : {y0, y1 - n}) DrawTexture(c, (int)x, (int)y, k);
}
void Dc::fleuron(V2 c, float w) const { art(key("fleuron"), {c.x - w / 2, c.y - w / 16, w, w / 8}, drawFleuron); }
void Dc::ribbon(V2 c, float w, float h, const std::string& s, Face f) const {
    float e = h * 1.4f; Rectangle l{c.x - w / 2 - e * .62f, c.y - h * .42f, e, h}; Texture2D t = g->art(key("ribbon"), (int)(e * S), (int)(h * S), drawRibbonEnd);
    Rectangle q = px(l), r = px(Rectangle{c.x + w / 2 + e * .62f - e, l.y, e, h}); const V2 uv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    V2 a_[4] = {{q.x, q.y}, {q.x + q.width, q.y}, {q.x + q.width, q.y + q.height}, {q.x, q.y + q.height}}, b[4] = {{r.x + r.width, r.y}, {r.x, r.y}, {r.x, r.y + r.height}, {r.x + r.width, r.y + r.height}};
    g->quad(t, a_, uv, al(WHITE)); g->quad(t, b, uv, al(WHITE));
    float lw = std::max(.03f * q.height, 1.5f), x0 = q.x + q.width - 1, x1 = r.x + 1;
    if (x1 > x0) { DrawRectangleRec({x0, q.y + .04f * q.height, x1 - x0, .76f * q.height}, al(PAPER_LT)); for (float y : {.04f, .8f}) DrawRectangleRec({x0, q.y + y * q.height - (y > .5f ? lw : 0), x1 - x0, lw}, al(INK)); }
    float size = h * .56f, tw = textW(f, size, s); if (tw > w - 10) { size *= (w - 10) / tw; }
    if (w > 60) text(f, size, {c.x, l.y + h * .42f + size * .35f}, s, INK, AL_CENTER);
}
void Dc::keycap(V2 c, float h, const std::string& s, Align al_, float* out) const {
    float tw = textW(F_BOLD, h * .56f, s), w = std::max(h, tw + h * .5f), x = al_ == AL_CENTER ? c.x - w / 2 : al_ == AL_RIGHT ? c.x - w : c.x;
    art(key("keycap"), {x, c.y - h / 2, w, h}, [](Canvas& k) {
        float H = (float)k.h, W_ = (float)k.w, r = H * .2f, lw = std::max(1.4f, H * .055f);
        auto rr = [&](float x0, float y0, float x1, float y1, float r) { Pts p; for (auto& a : {arc({x1 - r, y1 - r}, r, r, 0, 90, 6), arc({x0 + r, y1 - r}, r, r, 90, 180, 6), arc({x0 + r, y0 + r}, r, r, 180, 270, 6), arc({x1 - r, y0 + r}, r, r, 270, 360, 6)}) p.insert(p.end(), a.begin(), a.end()); return p; };
        k.fill(Path().poly(rr(0, 0, W_, H, r)), INK); k.fill(Path().poly(rr(lw, lw, W_ - lw, H * .86f, r * .8f)), PAPER_LT);
    });
    text(F_BOLD, h * .56f, {x + w / 2, c.y - h * .06f + h * .56f * .35f}, s, INK, AL_CENTER);
    if (out) *out = w;
}
void Dc::padBtn(V2 c, float h, char b) const {
    disc(c, h * .5f, INK); disc(c, h * .42f, PAPER_LT); text(F_BOLD, h * .6f, {c.x, c.y + h * .21f}, std::string(1, b), INK, AL_CENTER);
}
void Dc::bar(Rectangle r, float v, Color fill, float mark) const {
    art(key("bar", fill.r, fill.g, 1), r, [&](Canvas& c) { float h = (float)c.h, w = (float)c.w, lw = std::max(1.2f, h * .13f); c.fill(Path().rect(0, 0, w, h), INK); c.fill(Path().rect(lw, lw, w - 2 * lw, h - 2 * lw), PAPER_LT); c.hatch(Path().rect(lw, lw, w - 2 * lw, h - 2 * lw), INK, -.9f, 5, [](V2) { return .16f; }); });
    v = saturate(v); if (v > 0) {
        Rectangle q = px(r); float lw = std::max(1.2f, q.height * .13f) + 1; Rectangle f{q.x + lw, q.y + lw, (q.width - 2 * lw) * v, q.height - 2 * lw}; DrawRectangleRec(f, al(fill));
        DrawRectangleRec({f.x, f.y, f.width, std::max(1.f, f.height * .22f)}, al(alpha(PAPER_LT, .28f)));
    }
    if (mark >= 0) { float x = r.x + r.width * (.02f + .96f * saturate(mark)); line({x, r.y - 3}, {x, r.y + r.height + 3}, 2.2f, INK); disc({x, r.y - 4}, 2.6f, INK); }
}
void Dc::figure(const FigPart st[PART_COUNT], V2 feet, float h, float al_) const {
    static const PartId order[] = {P_FOOT_L, P_FOOT_R, P_SHIN_L, P_SHIN_R, P_THIGH_L, P_THIGH_R, P_PELVIS, P_BELLY, P_HEAD, P_CHEST, P_HAND_L, P_HAND_R, P_LARM_L, P_LARM_R, P_UARM_L, P_UARM_R};
    float s = h * S / 1.86f; V2 o = px(feet); o = {roundf(o.x), roundf(o.y)};
    for (PartId p : order) {
        Rectangle r = figPartRect(p); float x0 = floorf(r.x * s) - 1, y1 = ceilf((r.y + r.height) * s) + 1; int w = (int)ceilf(r.width * s) + 3, hh = (int)ceilf(r.height * s) + 3;
        Texture2D t = g->art(key("fig", p, st[p].hash()), w, hh, [&](Canvas& c) { c.T = {s, 0, 0, -s, -x0, y1}; c.ss = s < 260 ? 9 : 5; drawFigPart(c, p, st[p]); });
        DrawTexture(t, (int)(o.x + x0), (int)(o.y - y1), al(alpha(WHITE, al_)));
    }
}
}  // namespace ui
