#include <cctype>
#include <cstring>
#include "ui/ui_impl.h"
#ifdef __EMSCRIPTEN__
#include "web/web.h"
#endif
using namespace ui;

void Ui::Impl::setupPane(Pane& p, Rectangle r, bool mouse, int pad, bool keys) {
    // Narrow panes (split screen) are laid out 760-1100 units wide, wide ones 1180 and up.
    float S = std::min(r.height / 900, r.width / 760) * (inFight ? std::clamp(s->uiScale, .75f, 1.3f) : 1.f);
    S = std::min(S, r.width / 760); S = std::max(S, .5f);
    p.dc = {&g, r.x, r.y, S, r.width / S, r.height / S};
    p.mouse = mouse; p.pad = pad >= 0 && IsGamepadAvailable(pad); p.nav = {}; p.click = p.held = p.moved = false; p.wheel = 0;
    if (debugNoInput) { p.m = {-1e6f, -1e6f}; return; }
    if (mouse) {
        V2 q = GetMousePosition(); p.m = {(q.x - r.x) / S, (q.y - r.y) / S};
        p.click = IsMouseButtonPressed(0); p.held = IsMouseButtonDown(0); p.wheel = GetMouseWheelMove();
#ifdef __EMSCRIPTEN__
        p.click |= web::clicked();                              // a quick tap can start and end between two frames
#endif
        p.moved = Vector2Distance(q, lastMouse) > .5f || p.click;
    }
    if (keys) {
        auto k = [](int a) { return IsKeyPressed(a) || IsKeyPressedRepeat(a); };
        bool typing = textField != 0;
        p.nav.up |= k(KEY_UP); p.nav.down |= k(KEY_DOWN) || k(KEY_TAB); p.nav.left |= !typing && k(KEY_LEFT); p.nav.right |= !typing && k(KEY_RIGHT);
        p.nav.ok |= IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || (!typing && IsKeyPressed(KEY_SPACE)); p.nav.back |= IsKeyPressed(KEY_ESCAPE);
        if (!typing) { p.nav.x |= IsKeyPressed(KEY_R); p.nav.y |= IsKeyPressed(KEY_F); }
    }
    if (p.pad) {
        auto b = [&](int k) { return IsGamepadButtonPressed(pad, k); };
        p.nav.up |= b(GAMEPAD_BUTTON_LEFT_FACE_UP); p.nav.down |= b(GAMEPAD_BUTTON_LEFT_FACE_DOWN); p.nav.left |= b(GAMEPAD_BUTTON_LEFT_FACE_LEFT); p.nav.right |= b(GAMEPAD_BUTTON_LEFT_FACE_RIGHT);
        p.nav.ok |= b(GAMEPAD_BUTTON_RIGHT_FACE_DOWN); p.nav.back |= b(GAMEPAD_BUTTON_RIGHT_FACE_RIGHT); p.nav.x |= b(GAMEPAD_BUTTON_RIGHT_FACE_LEFT); p.nav.y |= b(GAMEPAD_BUTTON_RIGHT_FACE_UP);
        p.nav.start |= b(GAMEPAD_BUTTON_MIDDLE_RIGHT);
        float ax = GetGamepadAxisMovement(pad, GAMEPAD_AXIS_LEFT_X), ay = GetGamepadAxisMovement(pad, GAMEPAD_AXIS_LEFT_Y);
        float& rep = padRepeat[pad & 3];
        if (std::max(fabsf(ax), fabsf(ay)) < .5f) rep = 0;
        else if ((rep -= g.dt) <= 0) { rep = rep < -.5f ? .4f : .2f; if (fabsf(ax) > fabsf(ay)) (ax > 0 ? p.nav.right : p.nav.left) = true; else (ay > 0 ? p.nav.down : p.nav.up) = true; }
    }
}
void Ui::Impl::beginPane(Pane& p, uint64_t screen) {
    if (p.screen != screen) { p.screen = screen; p.open = 0; p.focus = 0; p.prev.clear(); p.eat = 0; textField = 0; }
    p.open += g.dt; p.cur.clear();
    if (p.nav.any() && !p.prev.empty()) {
        const Pane::Item* f = nullptr; for (auto& i : p.prev) if (i.id == p.focus) f = &i;
        bool lr = p.nav.left || p.nav.right;
        if (!f) { p.focus = p.prev[0].id; sound(0); }
        else if (!(lr && p.eat == p.focus)) {
            V2 d{(float)p.nav.right - p.nav.left, (float)p.nav.down - p.nav.up}, c{f->r.x + f->r.width / 2, f->r.y + f->r.height / 2};
            const Pane::Item* best = nullptr; float bs = 1e9f;
            for (auto& i : p.prev) {
                if (i.id == p.focus) continue;
                // distance along the direction from edge to edge, sideways offset counted heavier
                float along, side;
                if (d.x != 0) { along = d.x > 0 ? i.r.x + i.r.width / 2 - c.x : c.x - (i.r.x + i.r.width / 2); side = std::max(0.f, fabsf(i.r.y + i.r.height / 2 - c.y) - (i.r.height + f->r.height) / 2 * .8f); }
                else { along = d.y > 0 ? i.r.y + i.r.height / 2 - c.y : c.y - (i.r.y + i.r.height / 2); side = std::max(0.f, fabsf(i.r.x + i.r.width / 2 - c.x) - (i.r.width + f->r.width) / 2 * .8f); }
                if (along < 4) continue;
                float sc = along + side * 3 + (d.x != 0 ? fabsf(i.r.y - f->r.y) : fabsf(i.r.x - f->r.x)) * .05f;
                if (sc < bs) { bs = sc; best = &i; }
            }
            if (best) { p.focus = best->id; sound(0); }
        }
    }
    p.eat = 0;
}
void Ui::Impl::endPane(Pane& p) {
    if (!p.mouse && !p.focus && !p.cur.empty()) p.focus = p.cur[0].id;     // a gamepad pane always shows where you are
    p.prev = p.cur;
}
float Ui::Impl::anim(uint64_t id, float target, float speed) {
    float& v = anims[id]; v += (target - v) * (1 - expf(-speed * g.dt)); if (fabsf(target - v) < .002f) v = target; return v;
}
Ui::Impl::Hit Ui::Impl::hit(Pane& p, uint64_t id, Rectangle r, bool enabled, bool lr) {
    p.cur.push_back({id, r});
    bool in = p.mouse && CheckCollisionPointRec(p.m, r);
    if (in && p.moved && p.focus != id) { p.focus = id; sound(0); }
    if (p.mouse && p.moved && !in && p.focus == id && !p.pad) p.focus = 0;
    bool hot = p.focus == id; if (hot && lr) p.eat = id;
    bool press = (in && p.click) || (hot && p.nav.ok);
    if (press) { if (enabled) sound(1); else { sound(2); press = false; } }
    return {hot, press, anim(id ^ (uint64_t)(p.player + 1) << 60, hot ? 1.f : 0.f, 14)};
}
bool Ui::Impl::menuEntry(Pane& p, const char* id, V2 at, const std::string& label, float size, bool enabled) {
    const Dc& d = p.dc; float w = d.textW(F_BLACK, size, label); uint64_t k = key(id);
    Hit h = hit(p, k, {at.x - 20, at.y - size * .82f, w + 130, size * 1.12f}, enabled);
    float x = at.x + h.h * 30;
    if (h.h > .01f) {
        Dc q = d; q.a *= h.h;
        q.weapon(WID_LONGSWORD, {at.x - 30 + h.h * 22, at.y - size * .26f}, size * 1.25f, PI / 2);
        // a fresh cut under the word
        float e = easeOut(h.h); Pts c; for (int i = 0; i <= 14; i++) { float t = i / 14.f; c.push_back({x + (w + 14) * t * e - 4, at.y + size * .2f - sinf(t * 2.2f) * 3 + t * 2}); }
        q.curve(c, size * .1f, BLOOD, 0, 0);
    }
    d.text(F_BLACK, size, {x, at.y}, label, enabled ? INK : alpha(INK, .4f), AL_LEFT, 0);
    return h.press;
}
bool Ui::Impl::button(Pane& p, const char* id, Rectangle r, const std::string& label, bool enabled, bool strong, const std::string& hint) {
    const Dc& d = p.dc; Hit h = hit(p, key(id), r, enabled);
    float push = h.hot && p.held && p.mouse ? 2.f : 0.f; r.y += push;
    bool dark = strong || h.h > .5f; Dc q = d; if (!enabled) q.a *= .45f;
    q.rect({r.x + 4, r.y + 5 - push, r.width, r.height}, alpha(INK, .28f));
    q.rect(r, dark ? INK : PAPER_LT); q.frame(r, 0, std::min(28.f, r.height * .5f), dark ? (h.h > .5f ? GILT_LT : PAPER) : WHITE);
    if (dark && h.h > .5f) q.frame(r, 0, std::min(28.f, r.height * .5f), GILT_LT);
    float sz = std::min(r.height * .52f, 30.f); float tw = hint.empty() ? 0 : d.textW(F_BOLD, 18, hint) + 26;
    q.fit(F_BLACK, sz, {r.x + r.width / 2 + tw / 2, r.y + r.height / 2 + sz * .34f}, r.width - 40 - tw, label, dark ? PAPER_LT : INK, AL_CENTER);
    if (!hint.empty()) { if (p.pad) q.padBtn({r.x + 28, r.y + r.height / 2}, 26, hint[0]); else q.keycap({r.x + 28, r.y + r.height / 2}, 25, hint); }
    return h.press;
}
static void rowLabel(const Dc& d, Rectangle r, const std::string& label, float h) {
    if (h > .01f) { Dc q = d; q.a *= h; q.rect({r.x - 14, r.y, r.width + 28, r.height}, alpha(INK, .08f)); q.curve({{r.x - 14, r.y + r.height}, {r.x + r.width * .5f, r.y + r.height}, {r.x + r.width + 14, r.y + r.height}}, 2.4f, BLOOD, 0, 0); }
    d.fit(F_TEXT, 22, {r.x, r.y + r.height / 2 + 7}, r.width * .44f, label);
}
bool Ui::Impl::slider(Pane& p, const char* id, Rectangle r, const std::string& label, float& v, float lo, float hi, const std::string& show) {
    const Dc& d = p.dc; uint64_t k = key(id); Hit h = hit(p, k, r, true, true); rowLabel(d, r, label, h.h);
    float x0 = r.x + r.width * .46f, w = r.width * .42f, y = r.y + r.height / 2, old = v;
    if (p.mouse && p.held && h.hot && p.m.x > x0 - 16 && p.m.x < x0 + w + 16) v = Lerp(lo, hi, saturate((p.m.x - x0) / w));
    if (h.hot) v = std::clamp(v + ((float)p.nav.right - p.nav.left) * (hi - lo) / 20, lo, hi);
    if (p.mouse && h.hot && p.wheel != 0) v = std::clamp(v + p.wheel * (hi - lo) / 20, lo, hi);
    float t = (v - lo) / (hi - lo);
    d.line({x0, y}, {x0 + w, y}, 3, INK); for (int i = 0; i <= 10; i++) d.line({x0 + w * i / 10, y - (i % 5 ? 5.f : 9.f)}, {x0 + w * i / 10, y}, 1.6f, INK);
    d.curve({{x0, y}, {x0 + w * t * .5f, y}, {x0 + w * t, y}}, 6, INK, 6, 6);
    V2 c{x0 + w * t, y}; d.motif(MO_AXE, {c.x + 1, c.y - 2}, 34 + h.h * 6);
    d.text(F_BOLD, 20, {r.x + r.width, y + 7}, show, INK, AL_RIGHT);
    return v != old;
}
bool Ui::Impl::toggle(Pane& p, const char* id, Rectangle r, const std::string& label, bool& v) {
    const Dc& d = p.dc; Hit h = hit(p, key(id), r, true, true); rowLabel(d, r, label, h.h);
    bool ch = h.press || (h.hot && (p.nav.left || p.nav.right)); if (ch) v = !v;
    float t = anim(key(id, 7), v ? 1.f : 0.f, 16), x = r.x + r.width * .46f, y = r.y + r.height / 2; Rectangle b{x, y - 15, 30, 30};
    d.rect(b, PAPER_LT); d.frame(b, 0, 14);
    if (t > .02f) { Dc q = d; q.a *= saturate(t * 1.5f); q.curve({{x + 5, y - 1}, {x + 13, y + 9}, {x + 30, y - 17}}, 6 * t, BLOOD, 2, 1); }
    d.text(F_ITALIC, 21, {x + 46, y + 7}, v ? "ja" : "nei");
    return ch;
}
bool Ui::Impl::choice(Pane& p, const char* id, Rectangle r, const std::string& label, int& v, const std::vector<std::string>& names) {
    const Dc& d = p.dc; Hit h = hit(p, key(id), r, true, true); rowLabel(d, r, label, h.h); int n = (int)names.size(), old = v;
    if (h.hot) v += (int)p.nav.right - (int)p.nav.left;
    float x = r.x + r.width * .46f, w = r.width * .54f, y = r.y + r.height / 2;
    if (h.press) { if (p.mouse && p.m.x > x) v += p.m.x > x + w / 2 ? 1 : -1; else v = v + 1 >= n ? 0 : v + 1; }
    v = std::clamp(v, 0, n - 1);
    d.text(F_BOLD, 22, {x, y + 7}, "«", v > 0 ? INK : alpha(INK, .25f)); d.text(F_BOLD, 22, {x + w, y + 7}, "»", v < n - 1 ? INK : alpha(INK, .25f), AL_RIGHT);
    d.fit(F_BLACK, 24, {x + w / 2, y + 8}, w - 50, names[v], INK, AL_CENTER);
    return v != old;
}
bool Ui::Impl::field(Pane& p, const char* id, Rectangle r, const std::string& label, std::string& v, int maxBytes, bool address) {
    const Dc& d = p.dc; uint64_t k = key(id); Hit h = hit(p, k, r); if (h.press) { fieldAll = textField != k; textField = k; }
    if (p.click && p.mouse && !h.hot && textField == k) textField = 0;
    bool on = textField == k && p.focus == k, ch = false; if (textField == k && !on && p.focus) textField = 0;
    d.text(F_ITALIC, 19, {r.x + 2, r.y - 8}, label);
    d.rect(r, PAPER_LT); d.frame(r, on ? 2 : 0, 30);
    if (on && !debugNoInput) {
        auto put = [&](char32_t c) { std::string q = utf8enc(c); if (glyphIndex(c) < 0 && c != ' ') return; if (address && !(c < 128 && (isalnum((int)c) || strchr(".:-_", (int)c)))) return; if ((int)(v.size() + q.size()) <= maxBytes) { v += q; ch = true; } };
        bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL) || IsKeyDown(KEY_LEFT_SUPER);
        if (ctrl && IsKeyPressed(KEY_A)) fieldAll = true;
        auto wipe = [&] { if (fieldAll) { v.clear(); fieldAll = false; ch = true; } };        // a marked text gives way to what is typed
        for (int q; (q = GetCharPressed());) if (!ctrl) { wipe(); put((char32_t)q); }
        if (fieldAll && IsKeyPressed(KEY_BACKSPACE)) wipe();
        else if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) { auto u = utf8(v); if (!u.empty()) { u.pop_back(); v.clear(); for (char32_t c : u) v += utf8enc(c); ch = true; } }
        if (!c->paste.empty()) { wipe(); for (char32_t q : utf8(c->paste)) put(q); }
        if (!WEB && ctrl && IsKeyPressed(KEY_V)) if (const char* t = GetClipboardText()) { wipe(); if (address) v.clear(); for (char32_t c : utf8(t)) put(c); ch = true; }
    }
    float sz = 25; std::string sh = v; while (d.textW(F_TEXT, sz, sh) > r.width - 44) sh = utf8enc(0x2026) + sh.substr(4);
    float w = d.textW(F_TEXT, sz, sh); if (on && fieldAll) d.rect({r.x + 15, r.y + 10, w + 6, r.height - 20}, alpha(GILT, .45f)); d.text(F_TEXT, sz, {r.x + 18, r.y + r.height / 2 + 9}, sh);
    if (on && fmodf(g.time, 1) < .6f) d.line({r.x + 22 + w, r.y + 11}, {r.x + 22 + w, r.y + r.height - 11}, 2.4f, BLOOD);
    return ch;
}
void Ui::Impl::prompt(const Pane& p, V2 at, const std::string& k, char b, const std::string& t) {
    if (p.pad) { p.dc.padBtn({at.x + 13, at.y}, 26, b); p.dc.text(F_TEXT, 19, {at.x + 34, at.y + 6}, t); }
    else { float w; p.dc.keycap(at, 26, k, AL_LEFT, &w); p.dc.text(F_TEXT, 19, {at.x + w + 9, at.y + 6}, t); }
}
static const char* const INK_FS = R"(in vec2 fragTexCoord; in vec4 fragColor; out vec4 col; uniform float t; uniform float asp;
float h(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);}
float n(vec2 p){vec2 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);return mix(mix(h(i),h(i+vec2(1,0)),f.x),mix(h(i+vec2(0,1)),h(i+vec2(1,1)),f.x),f.y);}
void main(){vec2 p=vec2(fragTexCoord.x*asp,fragTexCoord.y);
 float v=n(p*3.)*.5+n(p*7.+5.)*.26+n(p*17.)*.15+n(p*41.)*.09;
 float d=length(p-vec2(asp*.5,.5))*.35; float e=t*1.5-.2-d-v;
 float a=smoothstep(-.012,.012,e); float rim=smoothstep(.0,.05,e);
 col=vec4(mix(vec3(.20,.15,.11),vec3(.094,.07,.06),rim),a);})";
// Ink runs over the sheet, the scene changes underneath, the ink dries away again.
void Ui::Impl::drawInk() {
    static Shader sh{}; static int lt = -1, la = -1;
    if (!sh.id) {
        const std::string fs = std::string(WEB ? "#version 300 es\nprecision highp float;\n" : "#version 330\n") + INK_FS;
        sh = LoadShaderFromMemory(nullptr, fs.c_str());
        lt = GetShaderLocation(sh, "t"); la = GetShaderLocation(sh, "asp");
    }
    float t = ink < 0 ? 1 + ink : ink; if (t <= 0) return;
    float W = (float)GetScreenWidth(), H = (float)GetScreenHeight(), asp = W / H; t = std::min(t, 1.25f);
    BeginShaderMode(sh); SetShaderValue(sh, lt, &t, SHADER_UNIFORM_FLOAT); SetShaderValue(sh, la, &asp, SHADER_UNIFORM_FLOAT);
    DrawTexturePro(g.white(), {0, 0, 4, 4}, {0, 0, W, H}, {0, 0}, 0, WHITE); EndShaderMode();
}
