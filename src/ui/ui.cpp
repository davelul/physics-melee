#include "ui/ui_impl.h"
using namespace ui;

Ui::Ui() : im(new Impl) {}
Ui::~Ui() = default;
bool Ui::wantsMouse() const { return im->mouseUi; }
bool Ui::paused() const { return im->pause; }
void Ui::openPause() { if (!im->pause) { im->pause = true; im->full.screen = 0; } }

void Ui::update(const UiContext& c, Settings& s, UiActions& out) {
    Impl& u = *im; u.c = &c; u.s = &s; u.out = &out;
    u.inFight = c.screen == UiContext::GAME && c.st && c.st->run.phase == RP_FIGHT;
    u.g.beginFrame(c.dt);
    const float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
    // the ink transition holds an app action back until the sheet is covered
    if (u.ink < 0) { u.ink += c.dt * 2.8f; if (u.ink >= 0) { out.app = u.pending; u.pending = UiActions::NONE; u.ink = 1.25f; } } else u.ink = std::max(0.f, u.ink - c.dt * 1.7f);
    if (c.screen == UiContext::MENU || !c.st) {
        u.pause = u.pauseSettings = u.pauseHelp = false; u.bannerText.clear(); u.feed.clear(); u.lastHitter.clear(); for (auto& h : u.hud) h = {};
        u.setupPane(u.full, {0, 0, W, H}, true, 0, true); if (u.ink < 0) { u.full.click = false; u.full.nav = {}; }
        if (u.full.click || u.full.nav.ok) u.menuT = std::max(u.menuT, 1.7f);
        u.menu(u.full); u.mouseUi = true;
    } else {
        const GameState& st = *c.st; RunPhase ph = st.run.phase;
        if (u.menuT > 0) { u.menuT = 0; u.page = Impl::MAIN; }
        if (ph != u.lastPhase) { u.lastPhase = ph; u.phaseT = 0; for (auto& h : u.hud) { h.practise = false; h.offerFocus = 0; if (ph == RP_FIGHT) h.stamps.clear(); } if (ph == RP_FIGHT) u.feed.clear(); }
        u.phaseT += c.dt; u.bannerT += c.dt; u.events(st);
        u.mouseUi = false; const size_t n = std::min(c.views.size(), u.panes.size());
        bool startPressed = false;
        for (size_t k = 0; k < n; k++) {
            const ViewCam& v = c.views[k]; Pane& p = u.panes[k]; p.player = std::clamp(v.player, 0, MAX_PLAYERS - 1);
            int pad = k < c.pads.size() ? c.pads[k] : n > 1 ? (int)k - 1 : 0; bool mouse = k < c.pads.size() ? c.pads[k] < 0 : k == 0;
            if (mouse && n == 1) pad = 0;                                  // alone: the gamepad may also turn the pages
            bool noPad = !mouse && !IsGamepadAvailable(pad);
            u.setupPane(p, v.viewport, mouse, pad, n == 1 || (k == 1 && noPad)); if (mouse && n > 1 && noPad) p.nav.back |= IsKeyPressed(KEY_ESCAPE);
            if (n == 1 && mouse && p.pad && !GetGamepadButtonPressed()) p.pad = false;      // prompts follow the keyboard
            startPressed |= p.nav.start; if (u.pause) { p.nav = {}; p.click = false; p.m = {-1e6f, -1e6f}; }
            BeginScissorMode((int)v.viewport.x, (int)v.viewport.y, (int)v.viewport.width, (int)v.viewport.height);
            if (ph == RP_FIGHT) { u.drawHud(p.dc, (int)k, v); p.screen = 0; }
            else if (ph == RP_LOBBY) { u.lobby(p, (int)k); if (mouse && !u.hud[k].practise) u.mouseUi = true; }
            else if (ph == RP_REWARD || ph == RP_INTERMISSION) { u.rewardOrShop(p, (int)k); u.mouseUi |= mouse; }
            else { u.endScreen(p, (int)k); u.mouseUi |= mouse; }
            EndScissorMode();
        }
        if (n > 1) { int x = (int)(W / 2); DrawRectangle(x - 3, 0, 6, (int)H, INK); DrawRectangle(x - 1, 0, 1, (int)H, PAPER); }
        bool esc = IsKeyPressed(KEY_ESCAPE) || startPressed;
        if (!u.pause && u.ink >= 0 && esc && !(ph == RP_LOBBY && u.hud[0].practise)) { u.pause = true; u.sound(1); u.full.screen = 0; }
        else if (u.pause) {
            u.inFight = false; u.setupPane(u.full, {0, 0, W, H}, true, 0, true);
            if (u.full.screen == 0) u.full.nav = {};
            u.pauseSheet(u.full); u.mouseUi = true;
        }
        if (c.paused) u.mouseUi = true;
    }
    if (u.ink != 0) u.drawInk();
    u.lastMouse = GetMousePosition();
    u.g.endFrame();
}
