// Everything in the interface that can be judged without a window: letters, line breaking, pictures and generated texts.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include "ui/raster.cpp"
#include "ui/font.cpp"
#include "ui/art.cpp"
#include "ui/art_motifs.cpp"
#include "ui/art_items.cpp"
#include "ui/art_figure.cpp"
#include "ui/content.cpp"
#include "sim/host.h"

static int fails = 0, strings = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; if (fails < 40) { printf("FAIL %s: ", #c); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static void readable(const std::string& s, const char* where) {
    strings++;
    for (char32_t c : ui::utf8(s)) if (c >= 32) CHECK(c == ' ' || ui::glyphIndex(c) >= 0, "no glyph U+%04X in %s: %s", (unsigned)c, where, s.c_str());
}
static float inked(const ui::Canvas& c) { size_t n = 0; for (size_t k = 3; k < c.px.size(); k += 4) n += c.px[k] > 40; return (float)n / (c.w * c.h); }
static uint64_t print(const ui::Canvas& c) { uint64_t h = 1469598103934665603ull; for (uint8_t b : c.px) h = (h ^ (b >> 3)) * 1099511628211ull; return h; }

static void letters() {
    using namespace ui;
    for (const char* s : {"ABCDEFGHIJKLMNOPQRSTUVWXYZÆØÅ", "abcdefghijklmnopqrstuvwxyzæøåéèêóòôü", "0123456789", ".,:;!?-–—…«»\"'()/%+&*=×·"}) readable(s, "the basic set");
    for (int f = 0; f < FACE_COUNT; f++) {
        std::map<uint64_t, char32_t> seen;
        for (int g = 0; g < glyphCount(); g++) {
            char32_t ch = glyphChar(g); CHECK(glyphIndex(ch) == g, "index of U+%04X", (unsigned)ch);
            if (ch == ' ' || ch == 0xA0) continue;
            Canvas c(48, 64); Path p; p.add(glyphPath((Face)f, g), {.04f, 0, 0, -.04f, 3, 46}); c.fill(p, {0, 0, 0, 255});
            float ink = inked(c); CHECK(ink > .002f && ink < .6f, "face %d U+%04X ink %.3f", f, (unsigned)ch, ink);
            if (ch < 0x180 && isalnum((int)(ch < 128 ? ch : 'a'))) { auto h = print(c); CHECK(!seen.count(h), "face %d: U+%04X looks like U+%04X", f, (unsigned)ch, (unsigned)seen[h]); seen[h] = ch; }
        }
    }
    CHECK(upper("blåbærgrøt på én dag") == "BLÅBÆRGRØT PÅ ÉN DAG", "%s", upper("blåbærgrøt på én dag").c_str());
    for (const char* s : {"Å", "øæ", "a…b", "«»"}) { std::string r; for (char32_t c : utf8(s)) r += utf8enc(c); CHECK(r == s, "%s", s); }
    for (const char* s : {"\xC3", "a\xE2\x80", "\xFF\xFEhei", ""}) { utf8(s); measure(F_TEXT, 20, s); wrap(F_TEXT, 20, s, 50); }       // broken names from the net must not hurt
    std::string t = "Kremmeren åpner luka. Han teller fingrene dine, og én av dem er visst hans egen, sier han.";
    for (int f = 0; f < FACE_COUNT; f++) for (float size : {14.f, 22.f, 60.f}) {
        CHECK(measure((Face)f, size, "Rødsnitt!") > measure((Face)f, size, "Rødsnitt"), "width grows");
        for (float w : {90.f, 240.f, 700.f}) {
            auto ls = wrap((Face)f, size, t, w); std::string joined; bool single = false;
            for (auto& l : ls) { single = l.find(' ') == std::string::npos; CHECK(single || measure((Face)f, size, l) <= w + 1, "face %d size %.0f line too wide: %s", f, size, l.c_str()); joined += (joined.empty() ? "" : " ") + l; }
            std::string a, b; for (char q : joined) if (q != ' ') a += q; for (char q : t) if (q != ' ') b += q; CHECK(a == b, "words lost at %.0f", w);
        }
    }
    CHECK(wrap(F_TEXT, 20, "én\nto", 900).size() == 2, "forced break");
}
static void tables() {
    for (auto& d : weaponDefs()) { readable(d.name, "weapon"); readable(d.desc, "weapon"); }
    for (auto& d : armorDefs()) readable(d.name, "armour");
    for (auto& d : relicDefs()) { readable(d.name, "relic"); readable(d.desc, "relic"); }
    for (auto& d : classDefs()) { readable(d.name, "class"); readable(d.desc, "class"); }
    // and every string literal in the game with a letter outside ASCII or a quote in it
    std::string here = __FILE__; size_t cut = here.find("tests"); if (cut == std::string::npos) return;
    for (const char* f : {"ui/content.cpp", "ui/screen_menu.cpp", "ui/screen_hud.cpp", "ui/screen_run.cpp", "rogue/director.cpp", "rogue/meta.cpp", "rogue/fighters.cpp", "rogue/items.cpp", "rogue/relics.cpp"}) {
        std::ifstream in(here.substr(0, cut) + "src/" + f); std::string line;
        while (std::getline(in, line)) {
            if (line.find("#include") != std::string::npos) continue;
            size_t com = line.find("//"); bool on = false; std::string s;
            for (size_t k = 0; k < line.size(); k++) { if (!on && k == com) break; if (line[k] == '\\') { k++; continue; } if (line[k] == '"') { if (on) { if (s.find_first_of("{%") == std::string::npos) readable(s, f); s.clear(); } on = !on; } else if (on) s += line[k]; }
        }
    }
}
static void pictures() {
    using namespace ui;
    std::set<uint64_t> prints; std::map<int, int> motifs;
    for (int m = 0; m < MO_COUNT; m++) { Canvas c = emblemCanvas(64); drawMotif(c, (Motif)m); CHECK(inked(c) > .03f, "motif %d is empty", m); CHECK(prints.insert(print(c)).second, "motif %d twice", m); }
    prints.clear();
    for (auto& d : relicDefs()) { if (!d.id) continue; Canvas c = emblemCanvas(72); drawRelic(c, d.id); CHECK(inked(c) > .3f, "relic %s", d.name); CHECK(prints.insert(print(c)).second, "two relics look the same: %s", d.name); motifs[relicMotif(d.id)]++; }
    CHECK(motifs.size() > relicDefs().size() / 2, "only %zu motifs for %zu relics", motifs.size(), relicDefs().size());
    for (auto& d : weaponDefs()) { if (!d.id) continue; Canvas c = emblemCanvas(48); drawWeapon(c, d.id); CHECK(inked(c) > .02f, "weapon %s", d.name); }
    for (auto& d : armorDefs()) { if (!d.id) continue; Canvas c = emblemCanvas(48); drawArmor(c, d.id); CHECK(inked(c) > .05f, "armour %s", d.name); }
    for (int b = 0; b < 32; b++) { Canvas c = emblemCanvas(40); drawStatus(c, 1u << b); }
    for (int k = 0; k <= 12; k++) { Canvas c = emblemCanvas(40); drawItem(c, (uint8_t)k, 9999); itemText((uint8_t)k, 9999); }        // unknown ids from a newer host
}
static void texts() {
    using namespace ui;
    for (auto& d : weaponDefs()) if (d.id) { WStats s = weaponStats(d.id); for (float v : {s.cut, s.stab, s.crush, s.speed, s.reach, s.range}) CHECK(v >= 0 && v <= 1.001f, "%s stat %f", d.name, v); }
    RunState r; r.players[0].connected = true; strcpy(r.players[0].name, "Åse"); r.seed = 3;
    for (int w = 0; w < 40; w++) for (int n = 1; n <= MAX_PLAYERS; n++) for (int won = 0; won < 2; won++) {
        r.wave = w; r.act = 1 + w / 5; r.seed = w * 97 + n;
        for (int p = 0; p < MAX_PLAYERS; p++) { r.players[p].connected = p < n; r.players[p].kills = w * p; r.players[p].dismembers = w; if (p) snprintf(r.players[p].name, sizeof r.players[p].name, "Spiller %d", p + 1); }
        auto b = ballad(r, won != 0); CHECK(b.size() == 4, "%zu lines", b.size());
        for (auto& l : b) { CHECK(!l.empty() && l.find_first_of("{}$") == std::string::npos, "%s", l.c_str()); readable(l, "ballad"); }
    }
    CHECK(roman(4) == "IV" && roman(9) == "IX" && roman(14) == "XIV", "roman");
    // the wound man follows the body
    Host h(3); h.join(0, "Åse"); for (int k = 0; k < 20; k++) h.tick();
    GameState& st = h.state(); Actor* a = st.actor(st.run.players[0].actor); FigPart f[PART_COUNT]; figureFrom(st, a, f);
    int lost = 0; for (auto& q : f) lost += q.lost; CHECK(!lost, "%d parts lost at birth", lost);
    h.sim.splitPiece(a->piece[P_LARM_L], {0, 1, 0}, .1f); a = st.actor(st.run.players[0].actor); h.tick(); a = st.actor(st.run.players[0].actor); figureFrom(st, a, f); CHECK(f[P_HAND_L].lost, "the hand went with the forearm"); CHECK(!f[P_HEAD].lost, "the head did not");
    figureFrom(st, nullptr, f); CHECK(f[P_HEAD].lost, "no body, no head");
}
int main() {
    letters(); tables(); pictures(); texts();
    printf("%d glyphs, %zu weapons, %zu armours, %zu relics, %d strings read: %d failures\n", ui::glyphCount(), weaponDefs().size(), armorDefs().size(), relicDefs().size(), strings, fails);
    if (strings < 200) fails++;
    return fails != 0;
}
