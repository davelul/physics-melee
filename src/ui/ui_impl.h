#pragma once
#include <array>
#include <deque>
#include <map>
#include "rogue/items.h"
#include "ui/draw.h"
#include "ui/ui.h"

namespace ui {
struct Nav { bool up = false, down = false, left = false, right = false, ok = false, back = false, x = false, y = false, start = false; bool any() const { return up || down || left || right; } };
// One player's part of the screen while menus are shown: drawing context, input device and keyboard/gamepad focus.
struct Pane {
    Dc dc{};
    bool mouse = false, pad = false;              // which devices drive it (pad = show gamepad prompts)
    V2 m{-1e6f, -1e6f}; bool click = false, held = false, moved = false; float wheel = 0;
    Nav nav;
    uint64_t focus = 0, eat = 0;                  // eat: focused widget that takes left/right itself
    struct Item { uint64_t id; Rectangle r; };
    std::vector<Item> prev, cur;
    int player = 0;
    float open = 0;                               // seconds since this screen appeared, for entrances
    uint64_t screen = 0;
};
struct Stamp { std::string word; float t = 0; V2 at; float rot; int seed; };
struct HitMark { float ang, t, mag; };
struct ViewHud {
    std::deque<V2> trail;
    std::vector<Stamp> stamps; std::vector<HitMark> hits;
    int combo = 0; float comboPop = 0, goldPop = 0; int gold = -1; float hitPop = 0, near = 0, sure = 0; uint8_t slot = 255; float slotT = 0;
    float bloodShown = 1, staminaShown = 1;
    int cls = 0; bool practise = false;           // lobby
    int offerFocus = 0; float buyFlash[16]{};
};
struct WStats { float cut, stab, crush, reach, speed, range; };   // 0..1 against the best in the table
WStats weaponStats(uint16_t def);
struct AStats { float guard, tough, weight; int parts; };
AStats armorStats(uint16_t def);
const char* className(WeaponClass c);
const char* partName(PartId p);
std::string roman(int n);
struct ItemText { std::string name, kind, desc; int tier; bool cursed; };
ItemText itemText(uint8_t kind, uint16_t id);
bool rangedWeapon(uint16_t def);
void figureFrom(const GameState& st, const Actor* a, FigPart out[PART_COUNT]);
void figureArmor(const uint16_t armor[PART_COUNT], FigPart out[PART_COUNT]);
std::vector<std::string> ballad(const RunState& r, bool victory);    // lines of the broadside
std::string joinNames(const RunState& r);
}  // namespace ui

struct Ui::Impl {
    using V2 = ui::V2; using Pane = ui::Pane; using Dc = ui::Dc;
    enum Page { MAIN, ONLINE, SETTINGS, HELP };
    ui::Gfx g;
    Page page = MAIN; bool pause = false, pauseSettings = false, pauseHelp = false;
    float menuT = 0;                              // since the main menu appeared (drives the title cut)
    float ink = 1.25f; UiActions::App pending = UiActions::NONE;     // ink transition: >1 covered, falls to 0
    std::array<Pane, MAX_PLAYERS> panes; Pane full;
    std::array<ui::ViewHud, MAX_PLAYERS> hud;     // by view
    bool mouseUi = true;
    const UiContext* c = nullptr; Settings* s = nullptr; UiActions* out = nullptr;
    std::unordered_map<uint64_t, float> anims;
    uint64_t textField = 0; bool fieldAll = false; float padRepeat[4]{}; V2 lastMouse{};
    // presentation state fed by events
    std::string bannerText; float bannerT = 99; RunPhase lastPhase = RP_LOBBY; float phaseT = 0;
    std::map<uint32_t, int> lastHitter;           // victim actor -> player slot
    struct Feed { std::string text; float t; }; std::deque<Feed> feed;
    int stampSeed = 1; bool debugNoInput = false;

    // widgets.cpp
    bool inFight = false;    // only the HUD follows the user's scale, full pages always fill the sheet
    void setupPane(Pane& p, Rectangle px, bool mouse, int pad, bool keys);
    void beginPane(Pane& p, uint64_t screen);
    void endPane(Pane& p);
    struct Hit { bool hot, press; float h; };     // h = eased hover 0..1
    Hit hit(Pane& p, uint64_t id, Rectangle r, bool enabled = true, bool ownsLR = false);
    float anim(uint64_t id, float target, float speed = 10);
    void sound(int k) { out->sound = std::max(out->sound, k); }
    void meta(int slot, MetaType t, int a = 0, int b = 0) { MetaCommand m; m.type = t; m.a = (int16_t)a; m.b = (int16_t)b; out->meta.push_back({slot, m}); }
    bool menuEntry(Pane& p, const char* id, V2 at, const std::string& label, float size = 40, bool enabled = true);
    bool button(Pane& p, const char* id, Rectangle r, const std::string& label, bool enabled = true, bool strong = false, const std::string& hint = "");
    bool slider(Pane& p, const char* id, Rectangle r, const std::string& label, float& v, float lo, float hi, const std::string& show);
    bool toggle(Pane& p, const char* id, Rectangle r, const std::string& label, bool& v);
    bool choice(Pane& p, const char* id, Rectangle r, const std::string& label, int& v, const std::vector<std::string>& names);
    bool field(Pane& p, const char* id, Rectangle r, const std::string& label, std::string& v, int maxBytes, bool address);
    void prompt(const Pane& p, V2 at, const std::string& key, char pad, const std::string& text);
    void go(UiActions::App a) { if (pending == UiActions::NONE) { pending = a; ink = -1; sound(4); } }
    void drawInk();
    // screens
    void menu(Pane& p);
    void mainPage(Pane& p); void onlinePage(Pane& p); void roomPage(Pane& p);
    bool settingsSheet(Pane& p, Rectangle r);     // true when closed
    bool helpSheet(Pane& p, Rectangle r);
    void woundMan(const Dc& d, V2 feet, float h);
    void title(const Dc& d, V2 c, float w);
    void lobby(Pane& p, int view);
    void rewardOrShop(Pane& p, int view);
    void endScreen(Pane& p, int view);
    void pauseSheet(Pane& p);
    void itemCard(Pane& p, Rectangle r, uint8_t kind, uint16_t id, int cost, bool afford, bool taken, bool showCost, float hot, const PlayerSlot& me, bool compact);
    void itemStats(const Dc& d, Rectangle r, uint8_t kind, uint16_t id, const PlayerSlot& me, bool names = true);
    void loadout(Pane& p, Rectangle r, int slot, bool sell);
    void relicRow(const Dc& d, V2 at, float w, const std::vector<uint16_t>& relics, float size, bool right, Pane* tip = nullptr);
    void readyRow(const Dc& d, V2 at, float w);
    void drawHud(const Dc& d, int view, const ViewCam& vc); void drawDial(const Dc& d, int view, const ViewCam& vc);
    void banner(const Dc& d);
    void events(const GameState& st);
    void stamp(int view, const std::string& w);
};
