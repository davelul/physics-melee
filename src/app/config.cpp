#include "app/config.h"
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace {
template <class F> void fields(Settings& s, F f) {
    f("mouseSens", s.mouseSens, .1f, 5.f); f("bladeSens", s.bladeSens, .1f, 5.f); f("invertY", s.invertY); f("fullscreen", s.fullscreen);
    f("quality", s.quality, 0, 2); f("master", s.master, 0.f, 1.f); f("music", s.music, 0.f, 1.f); f("sfx", s.sfx, 0.f, 1.f);
    f("shake", s.shake, 0.f, 2.f); f("gore", s.gore); f("name", s.name); f("lastHost", s.lastHost); f("uiScale", s.uiScale, .75f, 1.3f); f("style", s.style, 0, 1);
}
struct Reader {
    std::string key, val;
    void operator()(const char* k, float& v, float lo, float hi) { if (key == k) { float x = strtof(val.c_str(), nullptr); if (x == x) v = std::clamp(x, lo, hi); } }
    void operator()(const char* k, int& v, int lo, int hi) { if (key == k) v = std::clamp(atoi(val.c_str()), lo, hi); }
    void operator()(const char* k, bool& v) { if (key == k) v = val == "1"; }
    void operator()(const char* k, std::string& v) { if (key == k && !val.empty() && val.size() < 200) v = val; }
};
struct Writer {
    std::ostream& o;
    template <class T> void operator()(const char* k, T& v, T, T) { o << k << '=' << v << '\n'; }
    void operator()(const char* k, bool& v) { o << k << '=' << (v ? 1 : 0) << '\n'; }
    void operator()(const char* k, std::string& v) { o << k << '=' << v << '\n'; }
};
}  // namespace

void loadSettings(Settings& s, const std::string& path) {
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t eq = line.find('=');
        if (eq != std::string::npos) fields(s, Reader{line.substr(0, eq), line.substr(eq + 1)});
    }
}
void saveSettings(const Settings& s, const std::string& path) {
    std::ofstream o(path, std::ios::trunc);
    Settings c = s;
    if (o) fields(c, Writer{o});
}
