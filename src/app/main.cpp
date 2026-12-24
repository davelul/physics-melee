#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "app/input.h"
#include "audio/audio.h"
#include "gore/gore.h"
#include "net/net.h"
#include "render/renderer.h"
#include "sim/host.h"
#include "ui/ui.h"

// Command line, used for automated testing:
//   --solo | --split | --host | --join <ip>   skip the menu
//   --seed N        --bot      players swing by themselves
//   --shot f.png T  save a screenshot at game time T seconds (repeatable) and quit after the last one
//   --size W H
struct Shot { std::string file; float t; };
struct Options { int mode = 0; std::string ip = "127.0.0.1"; uint32_t seed = 0; bool bot = false; std::vector<Shot> shots; int w = 1600, h = 900; };

static Options parse(int c, char** v) {
    Options o;
    for (int k = 1; k < c; k++) {
        std::string a = v[k];
        auto next = [&] { return k + 1 < c ? v[++k] : (char*)""; };
        if (a == "--solo") o.mode = 1; else if (a == "--split") o.mode = 2; else if (a == "--host") o.mode = 3;
        else if (a == "--join") { o.mode = 4; o.ip = next(); }
        else if (a == "--seed") o.seed = (uint32_t)atoi(next()); else if (a == "--bot") o.bot = true;
        else if (a == "--shot") { std::string f = next(); o.shots.push_back({f, (float)atof(next())}); }
        else if (a == "--size") { o.w = atoi(next()); o.h = atoi(next()); }
    }
    return o;
}
static Intent botIntent(const GameState& st, int slot, float t) {
    Intent in;
    const Actor* me = st.actor(st.run.players[slot].actor); if (!me) return in;
    const Actor* e = nullptr;
    for (auto& a : st.actors) if (a.alive && a.team != me->team && (!e || length(a.pos - me->pos) < length(e->pos - me->pos))) e = &a;
    in.yaw = me->yaw;
    if (e) { Vector3 d = e->pos - me->pos; in.yaw = atan2f(d.x, d.z); in.move.y = length(d) > 1.3f ? 1.f : 0.f; }
    float ph = sinf(t * 7); in.blade = {std::clamp(ph * 1.6f, -1.f, 1.f), .35f * sinf(t * 2.3f)};
    return in;
}

struct Session {   // one running game: local host (+ optional server) or a client
    std::unique_ptr<Host> host; std::unique_ptr<NetServer> server; std::unique_ptr<NetClient> client;
    std::vector<LocalPlayer> local; float acc = 0;
    GameState& st() { return client ? client->state() : host->state(); }
};

int main(int argc, char** argv) {
    Options opt = parse(argc, argv);
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(opt.w, opt.h, "RØDSNITT");
    SetExitKey(0);
    Settings set;
    Renderer renderer; Gore gore; Audio audio; Ui ui;
    std::unique_ptr<Session> s;
    std::string error;
    uint32_t arenaKey = ~0u; float botT = 0; size_t shot = 0;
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
        s = std::move(n); arenaKey = ~0u;
    };
    if (opt.mode) start(opt.mode);
    bool quit = false;
    while (!quit && !WindowShouldClose()) {
        float dt = std::min(GetFrameTime(), .05f);
        if (!opt.shots.empty()) dt = 1 / 30.f;       // fixed step so screenshots are reproducible
        bool active = s && !ui.wantsMouse();
        if (active && !IsCursorHidden()) DisableCursor(); else if (!active && IsCursorHidden()) EnableCursor();
        UiContext uc; uc.dt = dt; uc.error = error;
        std::vector<ViewCam> views; std::vector<Vector3> ears;
        if (s) {
            if (s->client) s->client->poll(dt);
            if (s->client) s->local[0].slot = s->client->slot();
            GameState& st = s->st();
            for (auto& lp : s->local) {
                Intent in = lp.gather(set, active, dt);
                if (opt.bot) { in = botIntent(st, lp.slot, botT); lp.yaw = in.yaw; }
                if (s->client) s->client->input(in); else s->host->input(lp.slot, in);
            }
            float alpha = 1;
            if (s->host) {
                if (s->server) s->server->poll();
                s->acc += dt * st.timeScale;
                while (s->acc >= SIM_DT) { s->host->tick(); s->acc -= SIM_DT; botT += SIM_DT; }
                alpha = s->acc / SIM_DT;
                if (s->server) s->server->send();
            } else botT += dt;
            uint32_t key = st.run.arena * 7919u + st.run.seed;
            if (key != arenaKey) { arenaKey = key; renderer.loadArena(st.run.arena, st.run.seed); gore.loadArena(st.run.arena, st.run.seed); }
            float W = (float)GetScreenWidth(), H = (float)GetScreenHeight(); size_t n = s->local.size();
            for (size_t k = 0; k < n; k++) {
                Camera3D cam = s->local[k].camera(st, alpha, dt);
                views.push_back({cam, {W * k / n, 0, W / n, H}, s->local[k].slot}); ears.push_back(cam.position);
            }
            gore.update(st, dt * st.timeScale);
            audio.update(st, ears, dt);
            BeginDrawing();
            FrameInput fi{&st, alpha, (float)GetTime(), dt, &gore.extra, &gore.drops, &gore.newDecals, {}};
            renderer.draw(fi, views);
            uc.screen = UiContext::GAME; uc.st = &st; uc.views = views;
            if (s->server) uc.netInfo = s->server->describe();
        } else { BeginDrawing(); ClearBackground({237, 224, 194, 255}); }
        UiActions act;
        ui.update(uc, set, act);
        EndDrawing();
        if (s) s->st().events.clear();
        if (act.sound >= 0) audio.ui(act.sound);
        if (s) for (auto& [slot, m] : act.meta) { if (s->client) s->client->meta(m); else s->host->meta(slot, m); }
        switch (act.app) {
            case UiActions::START_SOLO: start(1); break; case UiActions::START_SPLIT: start(2); break;
            case UiActions::HOST_NET: start(3); break; case UiActions::JOIN_NET: opt.ip = set.lastHost; start(4); break;
            case UiActions::TO_MENU: s.reset(); break; case UiActions::QUIT: quit = true; break; default: break;
        }
        if (!opt.shots.empty() && s && s->st().time >= opt.shots[shot].t) {
            Image im = LoadImageFromScreen(); ExportImage(im, opt.shots[shot].file.c_str()); UnloadImage(im);
            if (++shot == opt.shots.size()) quit = true;
        }
    }
    s.reset();
    CloseWindow();
    return 0;
}
