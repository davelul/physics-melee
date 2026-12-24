#pragma once
// Everything the UI puts on the GPU: glyph atlas, cache of engraved art, anti-aliased strokes, and a drawing context
// in logical units so that every screen scales from 1280x720 to 4K and to half-width split-screen panes.
#include <functional>
#include <string>
#include <unordered_map>
#include "ui/art.h"
#include "ui/font.h"

namespace ui {
enum Align { AL_LEFT, AL_CENTER, AL_RIGHT };
uint64_t key(const char* tag, uint64_t a = 0, uint64_t b = 0, uint64_t c = 0);

class Gfx {
public:
    Gfx(); ~Gfx();
    void beginFrame(float dt);
    void endFrame();
    void text(Face f, int px, float x, float baseline, const std::string& s, Color col, int halo = 0, Color hc = PAPER_LT);
    // Generated once per (key, size). lazy: at most a few per frame, id 0 until ready.
    Texture2D art(uint64_t k, int w, int h, const std::function<void(Canvas&)>& draw, bool lazy = false, bool repeat = false);
    void quad(Texture2D t, const V2 p[4], const V2 uv[4], Color col);
    void poly(Texture2D t, const Pts& p, const Pts& uv, Color col);              // convex fan
    void strip(const Pts& p, const std::vector<float>& w, Color col);            // feathered polyline
    void disc(V2 o, float r, Color col);
    Texture2D white() const { return whiteTex; }
    float time = 0, dt = 0;
private:
    struct Slot { int page; short x, y, w, h, ox, oy; };
    struct Art { Texture2D t; int seen; };
    const Slot* glyph(Face f, int g, int px, int halo);
    std::unordered_map<uint64_t, Slot> slots;
    std::vector<Texture2D> pages; int cx = 0, cy = 0, rowH = 0;
    std::unordered_map<uint64_t, Art> arts; size_t artBytes = 0;
    Texture2D whiteTex{}; int frame = 0; double budget = 0;
};

struct Dc {     // drawing context: logical units, origin at the pane's top left
    Gfx* g; float ox, oy, S, W, H; float a = 1;           // a multiplies all alpha
    V2 px(V2 p) const { return {ox + p.x * S, oy + p.y * S}; }
    Rectangle px(Rectangle r) const { return {ox + r.x * S, oy + r.y * S, r.width * S, r.height * S}; }
    Color al(Color c) const { return alpha(c, a); }
    int fpx(float size) const { return std::max(13, (int)lroundf(size * S)); }
    float textW(Face f, float size, const std::string& s) const { return measure(f, (float)fpx(size), s) / S; }
    // y is the baseline; returns the width
    float text(Face f, float size, V2 p, const std::string& s, Color col = INK, Align al = AL_LEFT, float halo = 0, Color hc = PAPER_LT) const;
    float fit(Face f, float size, V2 p, float maxW, const std::string& s, Color col = INK, Align al = AL_LEFT, float halo = 0, Color hc = PAPER_LT) const;   // shrinks to maxW
    float para(Face f, float size, V2 p, float w, const std::string& s, Color col = INK, Align al = AL_LEFT, int maxLines = 99, float halo = 0) const;        // returns the next baseline
    int lines(Face f, float size, float w, const std::string& s) const { return (int)wrap(f, (float)fpx(size), s, w * S).size(); }
    void tex(Texture2D t, Rectangle r, Color tint = WHITE, float rot = 0) const;       // r in logical units, rot radians about the centre
    // engraved art drawn at its exact pixel size; draw gets a canvas of w x h pixels
    void art(uint64_t k, Rectangle r, const std::function<void(Canvas&)>& draw, Color tint = WHITE, float rot = 0, float scale = 1, bool lazy = false) const;
    void emblem(uint64_t k, V2 c, float size, const std::function<void(Canvas&)>& draw, Color tint = WHITE, float rot = 0, float scale = 1, bool lazy = false) const;
    void motif(Motif m, V2 c, float size, Color tint = WHITE, float rot = 0, float scale = 1) const;
    void item(uint8_t kind, uint16_t id, V2 c, float size, Color tint = WHITE, float scale = 1, float halo = 0) const;
    void weapon(uint16_t def, V2 c, float size, float ang, Color tint = WHITE, float halo = 0) const;
    void weaponTurned(uint16_t def, V2 c, float size, float rot, Color tint = WHITE) const;   // for animation: one picture, turned by the GPU
    void relic(uint16_t id, V2 c, float size, Color tint = WHITE) const;
    void rect(Rectangle r, Color c) const;
    void line(V2 a, V2 b, float w, Color c) const;
    void curve(const Pts& p, float w, Color c, float w0 = -1, float w1 = -1) const;    // tapered burin stroke
    void disc(V2 o, float r, Color c) const;
    void ring(V2 o, float r, float w, Color c, float deg0 = 0, float deg1 = 360) const;
    void paper() const;                                                                // fills the pane
    void sheet(Rectangle r, uint32_t seed = 1) const;                                  // parchment with torn edges
    void frame(Rectangle r, int style, float corner = 44, Color tint = WHITE) const;
    void border(float b) const;                                                        // vine border round the pane
    void fleuron(V2 c, float w) const;
    void ribbon(V2 c, float w, float h, const std::string& s, Face f = F_BLACK) const;
    void keycap(V2 c, float h, const std::string& s, Align al = AL_CENTER, float* w = nullptr) const;
    void padBtn(V2 c, float h, char b) const;                                          // A B X Y
    void bar(Rectangle r, float v, Color fill, float mark = -1) const;                 // engraved gauge, optional tick
    void figure(const FigPart st[PART_COUNT], V2 feet, float h, float alpha = 1) const;
};
float easeOut(float t);
float easeBack(float t);
}  // namespace ui
