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
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include "web/web.h"
#endif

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

class App {
public:
    explicit App(const Options& o) : opt(o), shooting(!o.shots.empty()) {}
    ~App();
    bool init();
    bool frame();                    // false: time to go
    bool advance(float dt, bool active);   // input, network and simulation; false while there is no game state to show
#ifdef __EMSCRIPTEN__
    void hiddenFrame();
    void begin();
    void leave() { s.reset(); }      // the page is closing: say goodbye to the others
#endif
private:
    void applySettings();
    void start(int mode);
    void drawGame(float dt, UiContext& uc, bool loud = true);
    float frameTime();
    Options opt;
    const bool shooting;
    std::string cfg, prof, error;
    Settings set;
    std::unique_ptr<Renderer> renderer; std::unique_ptr<Gore> gore; std::unique_ptr<Audio> audio; std::unique_ptr<Ui> ui;
    std::unique_ptr<Session> s;
#ifndef __EMSCRIPTEN__
    std::unique_ptr<NetDiscover> discover;
#else
    double last = web::now(); bool held = false;
    float slowT = 0, slowN = 0, autoScale = 1;
    void tuneScale(float dt);
    void load();
    int step = 0; bool loaded = false, begun = false;
#endif
    uint32_t arenaKey = ~0u; float menuT = 0, alpha = 1; size_t shot = 0;
    bool full = false, frozen = false, quit = false;
    GameState fake; UiContext fakeCtx;
};

bool App::init() {
    SetTraceLogLevel(LOG_WARNING);
#ifdef __EMSCRIPTEN__
    const std::string dir = "/";
    const char* keep[] = {"/roedsnitt.ini", "/roedsnitt.profil"};
    web::init(keep, 2);
    set.quality = 1; set.lastHost.clear();
    InitWindow(960, 540, "RØDSNITT");
    web::resize();
#else
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | (shooting ? 0u : (unsigned)FLAG_VSYNC_HINT));
    InitWindow(opt.w, opt.h, "RØDSNITT");
    const std::string dir = GetApplicationDirectory();
#endif
    if (!IsWindowReady()) { fprintf(stderr, "Fikk ikke åpnet et vindu med OpenGL 3.3\n"); return false; }
#ifndef __EMSCRIPTEN__
    SetWindowMinSize(960, 540);
#endif
    SetExitKey(0);
    cfg = dir + "roedsnitt.ini"; prof = dir + "roedsnitt.profil";
    if (!shooting) { loadSettings(set, cfg); if (!opt.bot) loadProfile(prof); }
    if (opt.quality >= 0) set.quality = std::clamp(opt.quality, 0, 2);
#ifndef __EMSCRIPTEN__               // a browser does the rest a piece at a time, see load()
    renderer = std::make_unique<Renderer>(); gore = std::make_unique<Gore>(); audio = std::make_unique<Audio>(); ui = std::make_unique<Ui>();
    applySettings();
    if (opt.ui >= 0) uiDebugPage(*ui, opt.ui);
    else if (opt.mode) start(opt.mode);
#endif
    return true;
}
App::~App() {
    if (!renderer) return;
    if (!shooting) saveSettings(set, cfg);
    s.reset();
#ifndef __EMSCRIPTEN__
    discover.reset();
#endif
    ui.reset(); audio.reset(); gore.reset(); renderer.reset();   // GPU and audio objects go before the window
    CloseWindow();
}
void App::applySettings() {
    renderer->settings.quality = set.quality; renderer->settings.gore = set.gore;
    renderer->settings.renderScale = set.quality == 0 ? .7f : 1.f; renderer->settings.shadows = set.quality > 0;
    gore->enabled = set.gore;
    audio->master = set.master; audio->music = set.music; audio->sfx = set.sfx;
    if (set.fullscreen != full && !opt.sized) {
        full = set.fullscreen;
#ifdef __EMSCRIPTEN__
        web::setFullscreen(full);
#else
        ToggleBorderlessWindowed();
#endif
    }
#ifdef __EMSCRIPTEN__
    renderer->settings.renderScale *= autoScale;
#endif
}
void App::start(int mode) {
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
    s = std::move(n); arenaKey = ~0u;
#ifndef __EMSCRIPTEN__
    discover.reset();
#endif
}

#ifdef __EMSCRIPTEN__
// Everything slow happens behind the front page, one piece per frame so that the bar there can move.
void App::load() {
    auto tell = [](float at, float next, const char* what) { web::progress(at, next, what); };
    switch (step) {
        case 0: tell(0, .08f, "Finner fram pensler og blekk"); break;
        case 1: renderer = std::make_unique<Renderer>(); gore = std::make_unique<Gore>(); break;
        case 2: audio = std::make_unique<Audio>(); ui = std::make_unique<Ui>(); applySettings(); break;
        case 3: {
            const float p = renderer->progress();
            tell(.08f + .52f * p, .60f, "Skjærer trykkplatene");
            if (p < 1) return;               // the browser compiles the shaders in its own time
            break;
        }
        case 4: tell(.60f, .72f, "Raker sanden på arenaen"); break;
        case 5: start(1); s->host->tick(); arenaKey = s->st().run.arena * 7919u + s->st().run.seed; renderer->loadArena(s->st().run.arena, s->st().run.seed); break;
        case 6: tell(.72f, .9f, "Slipper inn publikum"); break;
        case 7: case 8: {                    // the first pictures are the slowest, so nobody has to watch them
            UiContext uc; BeginDrawing(); drawGame(1 / 60.f, uc, false); EndDrawing();
            tell(step == 7 ? .92f : .97f, 1, "Slipper inn publikum"); break;
        }
        default:
            s.reset(); arenaKey = ~0u; gore = std::make_unique<Gore>(); applySettings();
            loaded = true; tell(1, 1, "Klart");
    }
    step++;
}
// The player pressed Start on the page.
void App::begin() {
    if (!loaded || begun) return;
    begun = true; last = web::now(); menuT = 0;
    if (std::string n = web::startName(); !n.empty()) { set.name = n; saveSettings(set, cfg); web::store(cfg); }
    if (std::string r = web::startRoom(); !r.empty()) { opt.mode = 4; opt.ip = r; }
    if (opt.ui >= 0) uiDebugPage(*ui, opt.ui);
    else if (opt.mode) start(opt.mode);
}
float App::frameTime() { double t = web::now(); float dt = (float)std::clamp(t - last, 0., .05); last = t; return dt; }
void App::hiddenFrame() {            // nobody is looking, but the others in the room play on
    float dt = frameTime();
    if (!s || !(s->server || s->client)) return;
    advance(dt, false);
    s->st().events.clear();
}
// A graphics card that cannot keep up gets fewer pixels to draw, a step at a time.
void App::tuneScale(float dt) {
    if (shooting || dt >= .049f) return;
    slowT += dt; slowN++;
    if (slowT < 2.5f) return;
    if (slowT / slowN > 1 / 42.f && autoScale > .5f) { autoScale = std::max(.5f, autoScale - .12f); applySettings(); }
    slowT = slowN = 0;
}
#else
float App::frameTime() { return std::min(GetFrameTime(), .05f); }
#endif

bool App::advance(float dt, bool active) {
    if (!s) return false;
    if (s->client) {
        s->client->poll(dt);
        if (s->client->status() == NetClient::CONNECTING) return false;
        s->local[0].slot = s->client->slot();
    }
    GameState& st = s->st();
    frozen = s->host && !s->server && ui->paused();
    for (size_t k = 0; k < s->local.size(); k++) {
        LocalPlayer& lp = s->local[k];
        Intent in = lp.gather(set, st, active, dt);
        if (opt.bot) { in = botPlay(s->bots[k], st, st.run.players[lp.slot].actor, dt * st.timeScale); lp.yaw = in.yaw; lp.pitch = in.pitch; }
        if (s->client) s->client->input(in); else s->host->input(lp.slot, in);
    }
    if (opt.bot && (s->metaT -= dt) <= 0) {
        s->metaT = .5f;
        for (auto& lp : s->local) for (auto& m : autoMeta(st, lp.slot)) if (s->client) s->client->meta(m); else s->host->meta(lp.slot, m);
    }
    alpha = 1;
    if (s->host) {
        if (s->server) s->server->poll();
        if (!frozen) s->acc += dt * st.timeScale;
        if (st.run.phase == RP_LOBBY && opt.wave > 1) st.run.wave = opt.wave - 1;
        while (s->acc >= SIM_DT) { s->host->tick(); s->acc -= SIM_DT; }
        alpha = s->acc / SIM_DT;
        if (s->server) s->server->send();
    }
    s->clock += dt;
    return true;
}
void App::drawGame(float dt, UiContext& uc, bool loud) {
    GameState& st = s->st();
    const float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
    if (s->client) uc.ping = s->client->ping();
    if (s->server) {
        uc.netInfo = s->server->describe();
#ifdef __EMSCRIPTEN__
        uc.room = s->server->room();
#endif
    }
    uint32_t key = st.run.arena * 7919u + st.run.seed;
    if (key != arenaKey) { arenaKey = key; renderer->loadArena(st.run.arena, st.run.seed); gore->loadArena(st.run.arena, st.run.seed); }
    std::vector<ViewCam> views;
    std::vector<Vector3> ears, forwards;
    size_t n = s->local.size();
    for (size_t k = 0; k < n; k++) {
        Camera3D cam = s->local[k].camera(st, alpha, dt);
        views.push_back({cam, {W * k / n, 0, W / n, H}, s->local[k].slot});
        ears.push_back(cam.position); forwards.push_back(normalize(cam.target - cam.position));
        uc.pads.push_back(s->local[k].gamepad);
    }
    gore->update(st, frozen ? 0 : dt * st.timeScale);
    if (loud) audio->update(st, ears, forwards, dt);
    FrameInput fi{&st, alpha, menuT, dt, &gore->extra, &gore->drops, &gore->newDecals, {}};
    for (int k = 0; k < MAX_PLAYERS; k++) fi.hurt[k] = hurtLevel(s->hurt[k], st.actor(st.run.players[k].actor), dt);
    renderer->draw(fi, views);
    uc.screen = UiContext::GAME; uc.st = &st; uc.views = views;
}

bool App::frame() {
#ifdef __EMSCRIPTEN__
    if (!loaded) load();
    if (!begun) return true;
#endif
    float dt = frameTime();
    if (shooting) dt = 1 / 30.f;       // fixed step so that screenshots are reproducible
    menuT += dt;
    if (s && s->client) {
        auto cs = s->client->status();
        if (cs == NetClient::FAILED || cs == NetClient::LOST) { error = s->client->error(); s.reset(); ui = std::make_unique<Ui>(); }
    }
    bool active = s && !ui->wantsMouse();
#ifdef __EMSCRIPTEN__
    web::resize(); web::pollClicks(); web::wantMouse(active && !opt.bot);
    if (full && !web::isFullscreen()) full = set.fullscreen = false;       // Esc or F11
    const bool has = web::hasMouse();
    if (held && !has && active) ui->openPause();        // Esc in a browser lets the mouse go and tells the game nothing
    held = has; active = active && has;
    const bool ready = !s || renderer->ready();
    web::setPlaying(s && !opt.bot);
#else
    active = active && IsWindowFocused();
    if (active && !IsCursorHidden()) DisableCursor(); else if (!active && IsCursorHidden()) EnableCursor();
    const bool ready = true;
#endif

    UiContext uc; uc.dt = dt; uc.error = error;
#ifdef __EMSCRIPTEN__
    uc.paste = web::pasted();
#endif
    const bool playing = opt.ui < 0 && ready && advance(dt, active);
    BeginDrawing();
    if (opt.ui >= 0) {
        uiDebugState(opt.ui, fake, fakeCtx, (float)GetScreenWidth(), (float)GetScreenHeight()); uiDebugEvents(opt.ui, fake, menuT, dt);
        uc = fakeCtx; uc.dt = dt;
        renderer->drawPaper(0, menuT);
    } else if (playing) {
        drawGame(dt, uc);
#ifdef __EMSCRIPTEN__
        tuneScale(dt);
#endif
    } else {
#ifdef __EMSCRIPTEN__
        if (s) uc.wait = ready ? "Leter etter rommet" : "Skjærer trykkplatene";
        audio->idle();
#else
        if (s) uc.error = "Kobler til " + opt.ip + " ...";
        if (!discover && !shooting) { discover = std::make_unique<NetDiscover>(); discover->start(); }
        if (discover) for (auto& g : discover->poll()) uc.lanGames.push_back(g.name + (g.compatible ? "" : " (annen versjon)") + "|" + g.address);
#endif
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
    const bool saved = profile().dirty && !shooting && !opt.bot && saveProfile(prof);
#ifdef __EMSCRIPTEN__
    if (act.settingsChanged) web::store(cfg);
    if (saved) web::store(prof);
    if (act.copyLink && s && s->server) web::copyLink(s->server->room());
#else
    (void)saved;
#endif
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
    return !quit;
}

#ifdef __EMSCRIPTEN__
static App* app = nullptr;           // lives as long as the page
extern "C" EMSCRIPTEN_KEEPALIVE void rs_hidden_frame() { if (app) app->hiddenFrame(); }
extern "C" EMSCRIPTEN_KEEPALIVE void rs_start() { if (app) app->begin(); }
extern "C" EMSCRIPTEN_KEEPALIVE void rs_leave() { if (app) app->leave(); }
int main(int argc, char** argv) {
    app = new App(parse(argc, argv));
    if (!app->init()) return 1;
    emscripten_set_main_loop([] { app->frame(); }, 0, false);
    return 0;
}
#else
int main(int argc, char** argv) {
    App app(parse(argc, argv));
    if (!app.init()) return 1;
    while (!WindowShouldClose() && app.frame()) {}
    return 0;
}
#endif
