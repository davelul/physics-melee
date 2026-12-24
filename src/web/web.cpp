#include "web/web.h"
#include <emscripten.h>
#include <cstdlib>

// clang-format off
EM_JS(void, jsInit, (), { Module['RSSide'].init(); })
EM_JS(int, jsWidth, (), { return Module['RSSide'].size()[0]; })
EM_JS(int, jsHeight, (), { return Module['RSSide'].size()[1]; })
EM_JS(void, jsWant, (int on), { Module['RSSide'].want(!!on); })
EM_JS(int, jsHas, (), { return Module['RSSide'].has() ? 1 : 0; })
EM_JS(double, jsTake, (int axis), { return Module['RSSide'].take(axis); })
EM_JS(int, jsClicks, (), { const n = Module['RSSide'].clicks; Module['RSSide'].clicks = 0; return n; })
EM_JS(void, jsRestore, (const char* f), { Module['RSSide'].restore(UTF8ToString(f)); })
EM_JS(void, jsStore, (const char* f), { Module['RSSide'].store(UTF8ToString(f)); })
EM_JS(void, jsPlaying, (int on), { Module['RSSide'].playing = !!on; })
EM_JS(void, jsFull, (int on), { Module['RSSide'].fullscreen(!!on); })
EM_JS(int, jsIsFull, (), { return document.fullscreenElement ? 1 : 0; })
EM_JS(void, jsCopy, (const char* room), { Module['RSSide'].copyLink(UTF8ToString(room)); })
EM_JS(void, jsStart, (int which, char* out, int cap), { stringToUTF8(Module['RSSide'].takeStart(which), out, cap); })
EM_JS(void, jsProgress, (double at, double next, const char* what), { const f = Module['RSSide'].progress; if (f) f(at, next, UTF8ToString(what)); })
EM_JS(int, jsHidden, (), { return document.hidden ? 1 : 0; })
// clang-format on

namespace web {
static std::string start(int which) { char b[128]{}; jsStart(which, b, sizeof b); return b; }
void init(const char* const* files, int count) { jsInit(); for (int k = 0; k < count; k++) jsRestore(files[k]); }
bool resize() {
    int w = jsWidth(), h = jsHeight();
    if (w == GetScreenWidth() && h == GetScreenHeight()) return false;
    SetWindowSize(w, h);
    return true;
}
void wantMouse(bool on) { static int was = -1; if (was != (int)on) jsWant(on); was = on; }
bool hasMouse() { return jsHas(); }
Vector2 mouseDelta() { return {(float)jsTake(0), (float)jsTake(1)}; }
static bool click = false;
void pollClicks() { click = jsClicks() > 0; }
bool clicked() { return click; }
void store(const std::string& f) { jsStore(f.c_str()); }
void setPlaying(bool on) { static int was = -1; if (was != (int)on) jsPlaying(on); was = on; }
void setFullscreen(bool on) { jsFull(on); }
bool isFullscreen() { return jsIsFull(); }
void copyLink(const std::string& room) { jsCopy(room.c_str()); }
std::string startRoom() { return start(0); }
std::string pasted() { return start(2); }
std::string startName() { return start(1); }
double now() { return emscripten_get_now() / 1000; }
void progress(float at, float next, const char* what) { jsProgress(at, next, what); }
bool hidden() { return jsHidden(); }
}  // namespace web
