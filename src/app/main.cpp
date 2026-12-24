#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "app/config.h"
#include "app/input.h"
#include "audio/audio.h"
#include "gore/gore.h"
#include "net/net.h"
#include "render/renderer.h"
#include "rogue/autoplay.h"
#include "rogue/meta.h"
#include "sim/bot.h"
#include "sim/host.h"
#include "ui/ui.h"
#include "ui/ui_debug.h"

// Command line, used for automated testing:
//   --solo | --split | --host | --join <ip>   skip the menu
//   --seed N        --bot      players fight and shop by themselves
//   --ui N          show UI debug screen N (see ui/ui_debug.h)
//   --wave N        start the run at wave N
//   --quality 0..2  --size W H
//   --shot f.png T  save a screenshot at game time T seconds (repeatable) and quit after the last one
struct Shot { std::string file; float t; };
struct Options {
    int mode = 0; std::string ip = "127.0.0.1"; uint32_t seed = 0; bool bot = false; std::vector<Shot> shots;
    int w = 1600, h = 900, ui = -1, quality = -1, wave = 1; bool sized = false;
};
static Options parse(int c, char** v) {
    Options o;
    for (int k = 1; k < c; k++) {
        std::string a = v[k];
        auto next = [&]() -> const char* { return k + 1 < c ? v[++k] : ""; };
        if (a == "--solo") o.mode = 1; else if (a == "--split") o.mode = 2; else if (a == "--host") o.mode = 3;
        else if (a == "--join") { o.mode = 4; o.ip = next(); }
        else if (a == "--seed") o.seed = (uint32_t)atoi(next()); else if (a == "--bot") o.bot = true;
        else if (a == "--ui") o.ui = atoi(next()); else if (a == "--wave") o.wave = std::clamp(atoi(next()), 1, 500); else if (a == "--quality") o.quality = atoi(next());
        else if (a == "--shot") { std::string f = next(); o.shots.push_back({f, (float)atof(next())}); }
        else if (a == "--size") { o.w = std::max(320, atoi(next())); o.h = std::max(200, atoi(next())); o.sized = true; }
    }
    return o;
}

struct Hurt { float blood = 1, flash = 0; uint16_t actor = 0; };
struct Session {   // one running game: a local host (+ optional server) or a client
    std::unique_ptr<Host> host; std::unique_ptr<NetServer> server; std::unique_ptr<NetClient> client;
    std::vector<LocalPlayer> local; std::vector<BotState> bots; float acc = 0, metaT = 0, clock = 0;
    Hurt hurt[MAX_PLAYERS];
    GameState& st() { return client ? client->state() : host->state(); }
    ~Session() { server.reset(); }   // the server refers to the host
};
// Ink closes in from the edges: a jolt for every loss of blood, and steadily when little is left.
static float hurtLevel(Hurt& h, const Actor* a, float dt) {
    if (!a) { h = {}; return 0; }
    if (h.actor != a->id) h = {a->blood, 0, a->id};
    h.flash = std::min(1.f, std::max(0.f, h.flash - dt * 1.1f) + std::max(0.f, h.blood - a->blood) * 9 );
    h.blood = a->blood;
    if (!a->alive || (a->status & ST_DOWN)) return .6f;
    return std::max(h.flash * .8f, saturate((.62f - a->blood) * 2.2f));
}

int main(int argc, char** argv) {
    Options opt = parse(argc, argv);
    const bool shooting = !opt.shots.empty();
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | (shooting ? 0u : (unsigned)FLAG_VSYNC_HINT));
    InitWindow(opt.w, opt.h, "RØDSNITT");
    if (!IsWindowReady()) { fprintf(stderr, "Fikk ikke åpnet et vindu med OpenGL 3.3\n"); return 1; }
    SetWindowMinSize(960, 540);
    SetExitKey(0);
    const std::string dir = GetApplicationDirectory(), cfg = dir + "roedsnitt.ini", prof = dir + "roedsnitt.profil";
    Settings set;
    if (!shooting) { loadSettings(set, cfg); if (!opt.bot) loadProfile(prof); }
    if (opt.quality >= 0) set.quality = std::clamp(opt.quality, 0, 2);

    auto renderer = std::make_unique<Renderer>(); auto gore = std::make_unique<Gore>(); auto audio = std::make_unique<Audio>(); auto ui = std::make_unique<Ui>();
    bool full = false;
    auto applySettings = [&] {
        renderer->settings.quality = set.quality; renderer->settings.gore = set.gore;
        renderer->settings.renderScale = set.quality == 0 ? .7f : 1.f; renderer->settings.shadows = set.quality > 0;
        gore->enabled = set.gore;
        audio->master = set.master; audio->music = set.music; audio->sfx = set.sfx;
        if (set.fullscreen != full && !opt.sized) { full = set.fullscreen; ToggleBorderlessWindowed(); }
    };
    applySettings();

    std::unique_ptr<Session> s;
    std::unique_ptr<NetDiscover> discover;
    std::string error;
    uint32_t arenaKey = ~0u; float menuT = 0; size_t shot = 0;
    auto start = [&](int mode) {
        auto n = std::make_unique<Session>();
        uint32_t seed = opt.seed ? opt.seed : (uint32_t)GetRandomValue(1, 1 << 30);
        error.clear();
        if (mode == 4) {
            n->client = NetClient::connect(opt.ip.empty() ? set.lastHost : opt.ip, DEFAULT_PORT, set.name, &error);
            if (!n->client) return;
            n->local.push_back({});
        } else {
            n->host = std::make_unique<Host>(seed);
            n->host->join(0, set.name.c_str()); n->local.push_back({});
            if (mode == 2) { n->host->join(1, "Spiller 2"); LocalPlayer p; p.slot = 1; p.gamepad = 0; n->local.push_back(p); }
            if (mode == 3) { n->server = NetServer::open(*n->host, DEFAULT_PORT, &error); if (!n->server) return; }
        }
        for (size_t k = 0; k < n->local.size(); k++) n->bots.emplace_back((uint32_t)(seed + k + 1));
        s = std::move(n); arenaKey = ~0u; discover.reset();
    };
    GameState fake; UiContext fakeCtx;
    if (opt.ui >= 0) uiDebugPage(*ui, opt.ui);
    else if (opt.mode) start(opt.mode);

    bool quit = false;
    while (!quit && !WindowShouldClose()) {
        float dt = std::min(GetFrameTime(), .05f);
        if (shooting) dt = 1 / 30.f;       // fixed step so that screenshots are reproducible
        menuT += dt;
        if (s && s->client) {
            auto cs = s->client->status();
            if (cs == NetClient::FAILED || cs == NetClient::LOST) { error = s->client->error(); s.reset(); ui = std::make_unique<Ui>(); }
        }
        bool active = s && !ui->wantsMouse() && IsWindowFocused();
        if (active && !IsCursorHidden()) DisableCursor(); else if (!active && IsCursorHidden()) EnableCursor();

        UiContext uc; uc.dt = dt; uc.error = error;
        std::vector<ViewCam> views;
        const float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
        BeginDrawing();
        if (opt.ui >= 0) {
            uiDebugState(opt.ui, fake, fakeCtx, W, H); uiDebugEvents(opt.ui, fake, menuT, dt);
            uc = fakeCtx; uc.dt = dt;
            renderer->drawPaper(0, menuT);
        } else if (s && !(s->client && s->client->status() == NetClient::CONNECTING)) {
            if (s->client) { s->client->poll(dt); s->local[0].slot = s->client->slot(); uc.ping = s->client->ping(); }
            GameState& st = s->st();
            const bool frozen = s->host && !s->server && ui->paused();
            for (size_t k = 0; k < s->local.size(); k++) {
                LocalPlayer& lp = s->local[k];
                Intent in = lp.gather(set, active, dt);
                if (opt.bot) { in = botPlay(s->bots[k], st, st.run.players[lp.slot].actor, dt * st.timeScale); lp.yaw = in.yaw; lp.pitch = in.pitch; }
                if (s->client) s->client->input(in); else s->host->input(lp.slot, in);
            }
            if (opt.bot && (s->metaT -= dt) <= 0) {
                s->metaT = .5f;
                for (auto& lp : s->local) for (auto& m : autoMeta(st, lp.slot)) if (s->client) s->client->meta(m); else s->host->meta(lp.slot, m);
            }
            float alpha = 1;
            if (s->host) {
                if (s->server) s->server->poll();
                if (!frozen) s->acc += dt * st.timeScale;
                if (st.run.phase == RP_LOBBY && opt.wave > 1) st.run.wave = opt.wave - 1;
                while (s->acc >= SIM_DT) { s->host->tick(); s->acc -= SIM_DT; }
                alpha = s->acc / SIM_DT;
                if (s->server) { s->server->send(); uc.netInfo = s->server->describe(); }
            }
            s->clock += dt;
            uint32_t key = st.run.arena * 7919u + st.run.seed;
            if (key != arenaKey) { arenaKey = key; renderer->loadArena(st.run.arena, st.run.seed); gore->loadArena(st.run.arena, st.run.seed); }
            std::vector<Vector3> ears, forwards;
            size_t n = s->local.size();
            for (size_t k = 0; k < n; k++) {
                Camera3D cam = s->local[k].camera(st, alpha, dt);
                views.push_back({cam, {W * k / n, 0, W / n, H}, s->local[k].slot});
                ears.push_back(cam.position); forwards.push_back(normalize(cam.target - cam.position));
                uc.pads.push_back(s->local[k].gamepad);
            }
            gore->update(st, frozen ? 0 : dt * st.timeScale);
            audio->update(st, ears, forwards, dt);
            FrameInput fi{&st, alpha, menuT, dt, &gore->extra, &gore->drops, &gore->newDecals, {}};
            for (int k = 0; k < MAX_PLAYERS; k++) fi.hurt[k] = hurtLevel(s->hurt[k], st.actor(st.run.players[k].actor), dt);
            renderer->draw(fi, views);
            uc.screen = UiContext::GAME; uc.st = &st; uc.views = views;
        } else {
            if (s) { s->client->poll(dt); uc.error = "Kobler til " + opt.ip + " ..."; }
            if (!discover && !shooting) { discover = std::make_unique<NetDiscover>(); discover->start(); }
            if (discover) for (auto& g : discover->poll()) uc.lanGames.push_back(g.name + (g.compatible ? "" : " (annen versjon)") + "|" + g.address);
            renderer->drawPaper(0, menuT);
        }
        UiActions act;
        ui->update(uc, set, act);
        EndDrawing();
        if (s) s->st().events.clear();
        fake.events.clear();
        if (act.sound >= 0) audio->ui(act.sound);
        if (act.settingsChanged) { applySettings(); if (!shooting) saveSettings(set, cfg); }
        if (s) for (auto& [slot, m] : act.meta) { if (s->client) s->client->meta(m); else s->host->meta(slot, m); }
        if (profile().dirty && !shooting && !opt.bot) saveProfile(prof);
        switch (act.app) {
            case UiActions::START_SOLO: start(1); break; case UiActions::START_SPLIT: start(2); break;
            case UiActions::HOST_NET: start(3); break;
            case UiActions::JOIN_NET: opt.ip = set.lastHost; if (!shooting) saveSettings(set, cfg); start(4); break;
            case UiActions::TO_MENU: s.reset(); break; case UiActions::QUIT: quit = true; break; default: break;
        }
        if (shooting && (s ? s->clock : menuT) >= opt.shots[shot].t) {
            Image im = LoadImageFromScreen(); ExportImage(im, opt.shots[shot].file.c_str()); UnloadImage(im);
            if (++shot == opt.shots.size()) quit = true;
        }
    }
    if (!shooting) saveSettings(set, cfg);
    s.reset(); discover.reset(); ui.reset(); audio.reset(); gore.reset(); renderer.reset();   // GPU and audio objects go before the window
    CloseWindow();
    return 0;
}
