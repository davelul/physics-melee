#include <cstring>
#include "ui/ui_impl.h"
using namespace ui;

// The title is a printed block that a blade cuts in two; the cut bleeds.
void Ui::Impl::title(const Dc& d, V2 c, float w) {
    const float h = w * .27f, t = menuT; const std::string word = "RØDSNITT";
    auto block = [&](Canvas& k) {
        float W = (float)k.w, H = (float)k.h, u = H / 100; k.T = {};
        Path b; b.poly(wobble(resample({{0, 0}, {W, 0}, {W, H}, {0, H}, {0, 0}}, 9 * u), 1.1f * u, .05f / u, 3)); k.fill(b, INK);
        k.fill(Path().rect(3.4f * u, 3.4f * u, W - 6.8f * u, 1.1f * u).rect(3.4f * u, H - 4.5f * u, W - 6.8f * u, 1.1f * u).rect(3.4f * u, 3.4f * u, 1.1f * u, H - 6.8f * u).rect(W - 4.5f * u, 3.4f * u, 1.1f * u, H - 6.8f * u), PAPER);
        // rays from behind the word
        k.setClip(Path().rect(6 * u, 6 * u, W - 12 * u, H - 12 * u));
        V2 o{W * .5f, H * 1.25f}; Path rays;
        for (int i = 0; i < 120; i++) { float a = PI + PI * (i + .5f) / 120, j = hash1(i * 7 + 1), r0 = H * (.95f + .25f * j), r1 = W * .75f; rays.line({{o.x + cosf(a) * r0, o.y + sinf(a) * r0}, {o.x + cosf(a) * r1, o.y + sinf(a) * r1}}, (1.f + j * .9f) * u, .2f * u, 1.6f * u); }
        k.fill(rays, PAPER);
        float size = H * 1.0f, tw = measure(F_BLACK, size, word); size *= (W - 26 * u) / tw; tw = W - 26 * u; size = std::min(size, H * 1.12f); tw = measure(F_BLACK, size, word);
        auto run = layout(F_BLACK, size, word); float x0 = (W - tw) / 2, y = H * .5f + size * .35f;
        Path letters; for (auto& p : run) letters.add(glyphPath(F_BLACK, p.glyph), {size / 1000, 0, 0, -size / 1000, x0 + p.x, y});
        Path fat; for (auto& q : letters.c) { Pts z = q; z.push_back(q[0]); fat.line(z, 5.2f * u); }
        k.fill(fat, INK); k.fill(letters, INK); Path thin; for (auto& q : letters.c) { Pts z = q; z.push_back(q[0]); thin.line(z, 1.4f * u); }
        k.fill(letters, PAPER_LT);
        k.hatch(letters, INK, .5f, std::max(3.2f, 2.4f * u), [&](V2 q) { return saturate((q.y - H * .58f) / (H * .4f)) * .62f; });
        k.clearClip();
    };
    Texture2D tx = g.art(key("title"), (int)(w * d.S), (int)(h * d.S), block);
    // cut line in block units (0..1): from the upper left to the lower right
    const V2 A{-.02f, .20f}, B{1.02f, .74f};
    float slash = saturate((t - .75f) / .16f), open = easeOut((t - .91f) / .5f), slip = open * h * .055f, press = 1 + .35f * (1 - easeOut(t / .35f));
    Dc q = d; q.a *= saturate(t * 4);
    auto half = [&](bool upper) {
        float ya = A.y + (B.y - A.y) * (0 - A.x) / (B.x - A.x), yb = A.y + (B.y - A.y) * (1 - A.x) / (B.x - A.x);
        Pts uv = upper ? Pts{{0, 0}, {1, 0}, {1, yb}, {0, ya}} : Pts{{0, ya}, {1, yb}, {1, 1}, {0, 1}}, p;
        V2 off = upper ? V2{-slip * .9f, -slip * .55f} : V2{slip * .9f, slip * .55f};
        for (V2 v : uv) p.push_back(q.px(V2{c.x + (v.x - .5f) * w * press + off.x, c.y + (v.y - .5f) * h * press + off.y}));
        g.poly(tx, p, uv, q.al(WHITE));
    };
    if (open <= 0) { q.tex(tx, {c.x - w / 2 * press, c.y - h / 2 * press, w * press, h * press}); }
    auto at = [&](float u, float side) { return V2{c.x + (A.x + (B.x - A.x) * u - .5f) * w, c.y + (A.y + (B.y - A.y) * u - .5f) * h + side}; };
    if (open > 0) {
        half(true); half(false);
        // blood wells up in the gap and runs
        Pts seam; std::vector<float> ws; for (int k = 0; k <= 40; k++) { float u = k / 40.f; seam.push_back(q.px(at(u, 0))); ws.push_back(q.S * slip * (1.05f + .5f * vnoise(u * 14, 3)) * saturate(sinf(u * PI) * 5)); }
        g.strip(seam, ws, q.al(BLOOD));
        for (int k = 0; k < 17; k++) {
            float u = .04f + .92f * (k + hash1(k * 31) * .8f) / 17, start = 1.1f + hash1(k * 17 + 3) * 2.6f, len = h * (.18f + .75f * powf(hash1(k * 13 + 5), 1.6f)), v = 1 - expf(-std::max(0.f, t - start) * (.28f + .3f * hash1(k)));
            if (v <= .01f) continue;
            V2 o = at(u, slip * .3f); float L = len * v, wd = w * (.0035f + .0045f * hash1(k * 7)); Pts p; for (int j = 0; j <= 10; j++) p.push_back({o.x + sinf(j * .5f + k) * .8f, o.y + L * j / 10});
            q.curve(p, wd, BLOOD, wd * 1.8f, wd * .9f); q.disc(p.back(), wd * .82f, BLOOD);
            // a drop lets go now and then
            float cyc = 5 + 6 * hash1(k * 3 + 1), ph = fmodf(t - start, cyc); if (t > start + 4 && ph < 1.1f) { float y = p.back().y + .5f * 900 * ph * ph; q.disc({p.back().x, y}, wd * .7f, alpha(BLOOD, 1 - ph)); }
        }
    }
    if (slash > 0 && t < 1.25f) {   // the blade itself, a white-hot stroke and the sword behind it
        float f = 1 - saturate((t - .95f) / .3f); Pts p; for (int k = 0; k <= 12; k++) p.push_back(at(-.12f + 1.24f * slash * k / 12, 0)); Dc z = q; z.a *= f; z.curve(p, 10, INK, 0, 3); z.curve(p, 5, PAPER_LT, 0, 2);
        V2 e = p.back(); z.weaponTurned(WID_LONGSWORD, e, h * 1.1f, atan2f((B.y - A.y) * h, (B.x - A.x) * w) + PI * .35f);
    }
}

// The medieval "wound man", with the arsenal of the game stuck in him.
void Ui::Impl::woundMan(const Dc& d, V2 feet, float h) {
    float s = h / 1.86f; auto at = [&](float x, float y) { return V2{feet.x + x * s, feet.y - y * s}; };
    struct St { WeaponClass cls; int nth; V2 hit; float ang, size; const char* label; };      // ang: direction the weapon comes from, 0 = from above, clockwise
    static const St S_[] = {
        {WC_SPEAR, 0, {-.10f, 1.10f}, -1.12f, .95f, "Tarmslyng"}, {WC_SWORD2H, 0, {.03f, 1.70f}, 1.08f, .72f, "Kløyvd"}, {WC_AXE1H, 1, {-.27f, 1.36f}, -.55f, .46f, "Armløs"},
        {WC_DAGGER, 0, {.09f, 1.38f}, .98f, .34f, "Hjertestukket"}, {WC_MACE1H, 2, {.115f, .52f}, 1.42f, .46f, "Knust kne"}, {WC_SWORD1H, 2, {-.10f, .74f}, -1.35f, .68f, "Halt"},
        {WC_POLEARM, 0, {.15f, .98f}, 1.62f, .95f, "Todelt"}};
    FigPart f[PART_COUNT]; f[P_BELLY].wounds.push_back({{.0f, .0f}, .1f, .09f, Wound::GASH}); f[P_THIGH_L].wounds.push_back({{0, .02f}, .3f, .06f, Wound::GASH}); f[P_CHEST].wounds.push_back({{-.1f, .05f}, .8f, .05f, Wound::GASH}); f[P_SHIN_R].wounds.push_back({{0, .16f}, 0, .06f, Wound::CRUSH});
    f[P_LARM_R].wounds.push_back({{0, .02f}, .2f, .04f, Wound::GASH});
    for (float x : {-.16f, .17f}) d.curve({at(x - .28f, -.01f), at(x, -.02f), at(x + .28f, -.005f)}, 3, INK, 0, 0);
    d.figure(f, feet, h);
    auto pick = [](WeaponClass c, int nth) -> uint16_t { uint16_t r = 0; for (auto& w : weaponDefs()) if (w.cls == c) { r = w.id; if (!nth--) break; } return r; };
    int n = 0; float t = menuT;
    for (auto& w : S_) {
        float in = easeOut((t - 1.2f - n * .16f) / .18f); n++;
        if (in <= 0) continue;
        uint16_t id = pick(w.cls, w.nth); if (!id) continue;
        V2 dir{sinf(w.ang), -cosf(w.ang)}, p = at(w.hit.x, w.hit.y); float sz = w.size * s, out = (sz * .47f - .035f * s) + (1 - in) * h * .5f;
        // drawWeapon tilts the tip clockwise from upright; the tip must point back along dir
        d.weapon(id, {p.x + dir.x * out, p.y + dir.y * out}, sz, w.ang + PI, WHITE, 2);
        if (in >= 1) {
            d.emblem(key("splat", n), p, .13f * s, [&](Canvas& c) { drawSplat(c, n); });
            Pts r; for (int j = 0; j <= 8; j++) r.push_back({p.x + sinf(j * .7f + n), p.y + .11f * s * j / 8 * easeOut((t - 2) / 5)}); d.curve(r, .009f * s, BLOOD, .012f * s, .007f * s);
        }
        if (w.label && h > 420) {
            Dc q = d; q.a *= saturate((t - 2.4f - n * .1f) * 2); float side = w.hit.x + dir.x * .2f < 0 ? -1.f : 1.f;
            V2 l{p.x + dir.x * sz * .98f + side * 6, p.y + dir.y * sz * .98f}; q.text(F_ITALIC, 20, {l.x, l.y + (dir.y < -.5f ? -8.f : 6.f)}, w.label, INK, side < 0 ? AL_RIGHT : AL_LEFT, 2, PAPER);
        }
    }
}

void Ui::Impl::menu(Pane& p) {
    const Dc& d = p.dc; menuT += g.dt;
    d.paper();
    if (!c->wait.empty()) {      // nothing to choose while a room or the plates are on their way
        beginPane(p, key("wait")); title(d, {d.W / 2, d.H * .40f}, std::min(d.W - 200, 700.f)); std::string dots((size_t)(g.time * 2.5f) % 4, '.'); float tw = d.textW(F_BLACK, 34, c->wait);
        d.text(F_BLACK, 34, {d.W / 2 - tw / 2, d.H * .72f}, c->wait + dots); d.fleuron({d.W / 2, d.H * .72f + 34}, 300);
        if (button(p, "stop", {d.W / 2 - 100, d.H - 130, 200, 48}, "Avbryt") || p.nav.back) go(UiActions::TO_MENU);
        endPane(p); d.border(d.W < 1000 ? 30.f : 38.f); return;
    }
    switch (page) {
        case MAIN: mainPage(p); break;
        case ONLINE: if (WEB) roomPage(p); else onlinePage(p); break;
        case SETTINGS: if (settingsSheet(p, {d.W / 2 - 430, 70, 860, d.H - 130})) page = MAIN; break;
        case HELP: if (helpSheet(p, {d.W / 2 - std::min(700.f, d.W / 2 - 60), 54, std::min(1400.f, d.W - 120), d.H - 108})) page = MAIN; break;
    }
    d.border(d.W < 1000 ? 30.f : 38.f);
}
void Ui::Impl::mainPage(Pane& p) {
    beginPane(p, key("main")); const Dc& d = p.dc; bool wide = d.W > 1150;
    float tw = std::min(d.W - 130, wide ? 860.f : 700.f), cx = wide ? d.W * .5f + 0 : d.W / 2;
    float menuX = wide ? d.W * .5f + 60 : d.W * .5f - 170;
    if (wide) woundMan(d, {d.W * .5f - 330, d.H - 74}, 496);
    title(d, {cx, 74 + tw * .135f}, tw);
    float y = 74 + tw * .27f + (wide ? 92 : 100), e = saturate((menuT - 1.1f) * 2.5f);
    Dc q = d; q.a *= e; q.text(F_ITALIC, 22, {menuX, y - 42}, "Et trykk i blekk og blod, for én til fire hender", INK);
    struct E { const char* id; const char* label; } es[] = {{"solo", "Spill alene"}, {"split", "Delt skjerm"}, {"host", "Lag nettspill"}, {"join", "Bli med i nettspill"}, {"set", "Innstillinger"}, {"help", "Slik spiller du"}, {"quit", "Avslutt"}};
    if (WEB) { es[2].label = "Lag et rom for venner"; es[3].label = "Bli med i et rom"; }
    float step = std::min(58.f, (d.H - 90 - y) / (WEB ? 5 : 7)); int row = -1;
    for (int k = 0; k < 7; k++) {
        if (WEB && (k == 1 || k == 6)) continue;
        row++;
        float in = easeOut((menuT - 1.0f - row * .06f) * 3); Pane* pp = &p; pp->dc.a = in;
        if (menuEntry(p, es[k].id, {menuX + (1 - in) * 60, y + 12 + row * step}, es[k].label, step * .74f)) switch (k) {
            case 0: go(UiActions::START_SOLO); break; case 1: go(UiActions::START_SPLIT); break; case 2: go(UiActions::HOST_NET); break;
            case 3: page = ONLINE; break; case 4: page = SETTINGS; break; case 5: page = HELP; break; case 6: go(UiActions::QUIT); break;
        }
        if (k == 1 && in >= 1) { bool pad = IsGamepadAvailable(0); d.text(F_ITALIC, 18, {menuX + d.textW(F_BLACK, step * .74f, es[k].label) + 26 + (p.focus == key("split") ? 32 : 0), y + 8 + k * step}, pad ? "mus + håndkontroll" : "krever håndkontroll", alpha(INK, .7f)); }
    }
    p.dc.a = 1;
    if (!c->error.empty()) { float w = std::min(620.f, d.W - 160); d.sheet({d.W / 2 - w / 2, d.H - 130, w, 66}, 7); d.motif(MO_SKULL, {d.W / 2 - w / 2 + 40, d.H - 98}, 38); d.para(F_TEXT, 20, {d.W / 2 - w / 2 + 72, d.H - 102}, w - 100, c->error, BLOOD_DK, AL_LEFT, 2); }
    endPane(p);
}
// Browser version: a name and a room code, that is all it takes.
void Ui::Impl::roomPage(Pane& p) {
    beginPane(p, key("online")); const Dc& d = p.dc; float w = 620, x = d.W / 2 - w / 2, e = easeOut(p.open * 2.6f), h = 470, y = std::max(60.f, d.H / 2 - h / 2) + (1 - e) * 40;
    p.dc.a = e; d.sheet({x - 40, y, w + 80, h}, 2);
    d.text(F_BLACK, 52, {d.W / 2, y + 82}, "Bli med i et rom", INK, AL_CENTER); d.fleuron({d.W / 2, y + 116}, 340);
    if (field(p, "name", {x + 20, y + 176, 330, 52}, "Navnet ditt", s->name, 23, false)) out->settingsChanged = true;
    if (field(p, "ip", {x + 380, y + 176, 220, 52}, "Romkoden", s->lastHost, 5, true)) { for (char& q : s->lastHost) q = (char)toupper((unsigned char)q); out->settingsChanged = true; }
    bool can = s->lastHost.size() == 5;
    if (button(p, "joingo", {x + 130, y + 270, 360, 60}, "Bli med", can, true) || (textField && p.nav.ok && can)) { textField = 0; go(UiActions::JOIN_NET); }
    d.para(F_ITALIC, 20, {x + 20, y + 372}, w - 230, "Koden står i forrommet hos den som lagde rommet.", INK, AL_LEFT, 2);
    if (button(p, "back", {x + w - 180, y + h - 84, 180, 48}, "Tilbake") || p.nav.back) { page = MAIN; sound(1); }
    p.dc.a = 1; endPane(p);
}
void Ui::Impl::onlinePage(Pane& p) {
    beginPane(p, key("online")); const Dc& d = p.dc; float w = 760, x = d.W / 2 - w / 2, e = easeOut(p.open * 2.6f), y = 90 + (1 - e) * 40;
    p.dc.a = e; d.sheet({x - 40, y, w + 80, d.H - 170}, 2);
    d.text(F_BLACK, 52, {d.W / 2, y + 82}, "Bli med i nettspill", INK, AL_CENTER); d.fleuron({d.W / 2, y + 116}, 340);
    if (field(p, "name", {x + 20, y + 176, 330, 52}, "Navnet ditt", s->name, 23, false)) out->settingsChanged = true;
    if (field(p, "ip", {x + 380, y + 176, 360, 52}, "Adressen til den som lager spillet", s->lastHost, 63, true)) out->settingsChanged = true;
    d.text(F_ITALIC, 18, {x + 380, y + 252}, "Lim inn med Ctrl+V", alpha(INK, .7f));
    if (button(p, "joingo", {x + 200, y + 276, 360, 60}, "Bli med", !s->lastHost.empty(), true) || (textField && p.nav.ok && !s->lastHost.empty())) { textField = 0; go(UiActions::JOIN_NET); }
    d.text(F_BLACK, 30, {x + 20, y + 402}, "Spill på ditt eget nett"); d.line({x + 20, y + 414}, {x + w - 20, y + 414}, 1.6f, INK);
    float yy = y + 430; int k = 0;
    for (auto& l : c->lanGames) {
        if (k >= 4) break; size_t b = l.find('|'); std::string nm = b == std::string::npos ? "Åpent spill" : l.substr(0, b), ad = b == std::string::npos ? l : l.substr(b + 1);
        char id[16]; snprintf(id, sizeof id, "lan%d", k); Rectangle r{x + 20, yy, w - 40, 46}; Hit h = hit(p, key(id), r); if (h.h > 0) d.rect(r, alpha(INK, .1f * h.h));
        d.motif(MO_SHIELD, {r.x + 24, r.y + 23}, 34); d.text(F_BOLD, 22, {r.x + 54, r.y + 31}, nm); d.text(F_TEXT, 20, {r.x + r.width - 14, r.y + 31}, ad, INK, AL_RIGHT);
        if (h.press) { s->lastHost = ad; out->settingsChanged = true; go(UiActions::JOIN_NET); } yy += 50; k++;
    }
    if (!k) { d.para(F_ITALIC, 20, {x + 20, y + 448}, w - 40, "Ingen har slått opp kampkunngjøringer i nærheten. Få adressen av vennen din; den står i forrommet hos den som lager spillet."); }
    if (!c->error.empty()) d.para(F_TEXT, 20, {x + 20, d.H - 150}, w - 220, c->error, BLOOD, AL_LEFT, 2);
    if (button(p, "back", {x + w - 180, d.H - 146, 180, 48}, "Tilbake") || p.nav.back) { page = MAIN; sound(1); }
    p.dc.a = 1; endPane(p);
}
bool Ui::Impl::settingsSheet(Pane& p, Rectangle r) {
    beginPane(p, key("settings")); float e = easeOut(p.open * 2.6f); r.y += (1 - e) * 40; p.dc.a = e; const Dc& d = p.dc;
    d.sheet(r, 3); d.text(F_BLACK, 48, {r.x + r.width / 2, r.y + 68}, "Innstillinger", INK, AL_CENTER); d.fleuron({r.x + r.width / 2, r.y + 96}, 300);
    float x = r.x + 60, w = r.width - 120, h = std::min(42.f, (r.height - 122 - 120 - 84) / 12), y = r.y + 118; bool ch = false; auto pct = [](float v) { return std::to_string((int)lroundf(v * 100)) + " %"; };
    auto row = [&] { Rectangle q{x, y, w, h}; y += h; return q; };
    auto head = [&](const char* t) { y += 8; d.text(F_BLACK, 26, {x, y + 24}, t); d.line({x + d.textW(F_BLACK, 26, t) + 14, y + 17}, {x + w, y + 17}, 1.4f, alpha(INK, .6f)); y += 32; };
    head("Hånd"); ch |= choice(p, "st", row(), "Styring", s->style, {"Klikk og hogg", "Fri klinge"}); ch |= slider(p, "ms", row(), "Musefart", s->mouseSens, .2f, 3, pct(s->mouseSens)); ch |= slider(p, "bs", row(), "Klingefart", s->bladeSens, .3f, 2.5f, pct(s->bladeSens)); ch |= toggle(p, "iy", row(), "Snu opp og ned", s->invertY);
    head("Øre"); ch |= slider(p, "v0", row(), "Alt", s->master, 0, 1, pct(s->master)); ch |= slider(p, "v1", row(), "Musikk", s->music, 0, 1, pct(s->music)); ch |= slider(p, "v2", row(), "Lyder", s->sfx, 0, 1, pct(s->sfx));
    head("Øye"); ch |= choice(p, "q", row(), "Kvalitet", s->quality, {"Enkel", "God", "Praktfull"}); ch |= slider(p, "sh", row(), "Skjermristing", s->shake, 0, 1.5f, pct(s->shake)); ch |= slider(p, "us", row(), "Tall og figurer i kamp", s->uiScale, .75f, 1.3f, pct(s->uiScale));
    ch |= toggle(p, "go", row(), "Blod og innmat", s->gore); ch |= toggle(p, "fs", row(), "Fullskjerm", s->fullscreen);
    if (ch) out->settingsChanged = true;
    bool back = button(p, "back", {r.x + r.width / 2 - 100, r.y + r.height - 74, 200, 48}, "Tilbake") || p.nav.back;
    p.dc.a = 1; endPane(p); if (back) { sound(1); menuT = std::max(menuT, 3.f); } return back;
}
bool Ui::Impl::helpSheet(Pane& p, Rectangle r) {
    beginPane(p, key("help")); float e = easeOut(p.open * 2.6f); r.y += (1 - e) * 40; p.dc.a = e; const Dc& d = p.dc; float t = g.time;
    d.sheet(r, 4); d.text(F_BLACK, 46, {r.x + r.width / 2, r.y + 62}, "Slik spiller du", INK, AL_CENTER);
    float x = r.x + 50, W = r.width - 100, cw = W / 3 - 14, y = r.y + 92, ph = std::min(290.f, r.height * .36f);
    auto panel = [&](int k, const char* t1, const char* t2, auto draw) {
        float px = x + k * (W / 3 + 7); Rectangle q{px, y, cw, ph}; d.rect(q, alpha(PAPER_LT, .7f)); d.frame(q, 1, 46); draw(V2{px + cw / 2, y + ph / 2});
        d.fit(F_BLACK, 27, {px + cw / 2, y + ph + 34}, cw, t1, INK, AL_CENTER); d.para(F_TEXT, 19, {px + 4, y + ph + 60}, cw - 8, t2, INK);
    };
    FigPart body[PART_COUNT];
    panel(0, s->style ? "Musa er klingen" : "Sikt og klikk", s->style ? "Sving musa, og sverdet følger etter. Kuttet går nøyaktig der eggen går. Fart og tyngde avgjør hvor dypt." : "Et klikk hogger der du sikter, i den retningen du drar musa. Hold knappen inne og dra for å føre klingen selv. Tykk ring betyr at du når fram.", [&](V2 o) {
        float a = sinf(t * 1.7f), prev = sinf(t * 1.7f - .5f); V2 m{o.x - cw * .24f + a * 46, o.y + 26 - fabsf(a) * 12};
        d.curve(smooth({{o.x - cw * .24f - 62, o.y + 80}, {o.x - cw * .24f, o.y + 90}, {o.x - cw * .24f + 62, o.y + 80}}, false), 3, INK, 0, 0); d.emblem(key("mouse", 9), m, 96, [](Canvas& c) { drawMouse(c, -1); });
        V2 h{o.x + cw * .2f, o.y + 86}; Pts tr; for (int k = 0; k <= 14; k++) { float q = Lerp(prev, a, k / 14.f) * .95f; tr.push_back({h.x + sinf(q) * 158, h.y - cosf(q) * 158}); } d.curve(tr, 14, alpha(BLOOD, .85f), 0, 9);
        float q = a * .95f; d.weaponTurned(WID_LONGSWORD, {h.x + sinf(q) * 74, h.y - cosf(q) * 74}, 170, q);
    });
    panel(1, "Kropp har deler", "Hogg av armen, så slipper han sverdet. Hogg av beinet, så kryper han. Hode og hjerte er kort vei hjem.", [&](V2 o) {
        FigPart f[PART_COUNT]; f[P_UARM_L].wounds.push_back({{0, -.08f}, .3f, .05f, Wound::GASH}); f[P_LARM_L].lost = f[P_HAND_L].lost = true; f[P_SHIN_R].lost = f[P_FOOT_R].lost = true; f[P_THIGH_R].wounds.push_back({{0, -.2f}, 0, .06f, Wound::GASH}); f[P_HEAD].armor = 3; f[P_CHEST].armor = 2; f[P_BELLY].wounds.push_back({{0, 0}, .1f, .08f, Wound::GASH});
        d.figure(f, {o.x, o.y + 112}, 224); float k = .5f + .5f * sinf(t * 3); d.curve({{o.x - 96, o.y - 52}, {o.x - 40, o.y - 30}, {o.x - 8, o.y + 2}}, 3 + k * 2, BLOOD, 0, 0);
    });
    panel(2, "Hold sammen", "Venner som ligger nede, blør ut. Gå bort og hold E for å dra dem opp igjen. Kremmeren syr på det dere mister.", [&](V2 o) {
        FigPart f[PART_COUNT]; f[P_CHEST].armor = 3; f[P_HEAD].armor = 1; d.figure(f, {o.x - 74, o.y + 106}, 204); FigPart q[PART_COUNT]; q[P_CHEST].armor = 1; q[P_UARM_R].armor = q[P_UARM_L].armor = 2; q[P_THIGH_L].wounds.push_back({{0, 0}, .4f, .06f, Wound::GASH}); d.figure(q, {o.x + 74, o.y + 106}, 196); d.motif(MO_HEART, {o.x, o.y - 78 + sinf(t * 5) * 2}, 46);
    });
    y += ph + 172; d.line({x, y - 22}, {x + W, y - 22}, 1.6f, alpha(INK, .6f));
    struct K { const char* key; char pad; const char* text; const char* pt; };
    static const K ks[] = {{"WASD", 0, "Gå", "Venstre stikke"}, {"V. mus", 0, "Hogg, spenn buen", "RT"}, {"H. mus", 0, "Dekk deg med våpen eller skjold", "LT"}, {"Hjul / F", 0, "Stikk rett fram", "RB"}, {"Mellomrom", 0, "Hopp", "A"}, {WEB ? "C" : "Ctrl", 0, "Kast deg unna", "B"},
        {"Shift", 0, "Spring", "L3"}, {"Q", 0, "Spark", "Y"}, {"E", 0, "Ta opp, hjelp en venn", "X"}, {"G", 0, "Slipp våpenet", "–"}, {"1 2 3", 0, "Bytt våpen", "Styrekors"}, {"Esc", 0, "Pause", "Start"}};
    int cols = W > 1000 ? 3 : 2, rows = (12 + cols - 1) / cols; float rh = std::min(40.f, (r.y + r.height - 78 - y) / rows), kw = W / cols;
    for (int k = 0; k < 12; k++) {
        V2 q{x + (k / rows) * kw, y + 8 + (k % rows) * rh}; float w1; d.keycap({q.x, q.y + 6}, 27, ks[k].key, AL_LEFT, &w1); float tx = q.x + 122;
        d.text(F_TEXT, 18, {tx, q.y + 12}, ks[k].text); d.text(F_ITALIC, 18, {q.x + kw - 26, q.y + 12}, ks[k].pt, alpha(INK, .72f), AL_RIGHT);
    }
    d.para(F_ITALIC, 18, {x, r.y + r.height - 44}, W - 240, "Med håndkontroll hogger RT der du sikter, og høyre stikke fører klingen. Hold LB for å se deg rundt.", alpha(INK, .85f), AL_LEFT, 2);
    bool back = button(p, "back", {r.x + r.width - 230, r.y + r.height - 70, 180, 46}, "Tilbake") || p.nav.back;
    p.dc.a = 1; endPane(p); if (back) { sound(1); menuT = std::max(menuT, 3.f); } return back;
}
void Ui::Impl::pauseSheet(Pane& p) {
    const Dc& d = p.dc; d.rect({0, 0, d.W, d.H}, alpha(INK, .5f));
    if (pauseSettings) { if (settingsSheet(p, {d.W / 2 - std::min(430.f, d.W / 2 - 30), 50, std::min(860.f, d.W - 60), d.H - 100})) pauseSettings = false; return; }
    if (pauseHelp) { if (helpSheet(p, {d.W / 2 - std::min(700.f, d.W / 2 - 30), 40, std::min(1400.f, d.W - 60), d.H - 80})) pauseHelp = false; return; }
    beginPane(p, key("pause")); float e = easeBack(p.open * 4), w = 520, h = 560; Rectangle r{d.W / 2 - w / 2, d.H / 2 - h / 2 + (1 - e) * 60, w, h}; p.dc.a = saturate(p.open * 6);
    d.sheet(r, 5); d.motif(MO_SKULL, {r.x + w / 2, r.y + 66}, 74); d.text(F_BLACK, 50, {r.x + w / 2, r.y + 154}, "Hvilepust", INK, AL_CENTER);
    d.text(F_ITALIC, 20, {r.x + w / 2, r.y + 184}, c->ping >= 0 || !c->netInfo.empty() ? "De andre slåss videre uten deg" : "Selv ravnene venter", INK, AL_CENTER); d.fleuron({r.x + w / 2, r.y + 210}, 260);
    if (!c->room.empty()) { d.text(F_BOLD, 26, {r.x + w / 2, r.y + h + 40}, "Rom " + c->room, PAPER, AL_CENTER); if (button(p, "cpy", {r.x + w / 2 - 110, r.y + h + 56, 220, 44}, "Kopier lenke")) out->copyLink = true; }
    struct E { const char* id; const char* l; } es[] = {{"res", "Fortsett"}, {"set", "Innstillinger"}, {"hlp", "Slik spiller du"}, {"rst", "Begynn på nytt"}, {"men", "Til hovedmenyen"}};
    bool host = c->ping < 0;
    for (int k = 0; k < 5; k++) if (menuEntry(p, es[k].id, {r.x + 130, r.y + 276 + k * 56}, es[k].l, 38, k != 3 || host)) switch (k) {
        case 0: pause = false; break; case 1: pauseSettings = true; break; case 2: pauseHelp = true; break;
        case 3: meta(c->views.empty() ? 0 : c->views[0].player, MC_RESTART); pause = false; break; case 4: go(UiActions::TO_MENU); break;
    }
    if (p.open > .1f && (p.nav.back || p.nav.start)) { pause = false; sound(1); }
    p.dc.a = 1; endPane(p);
}
