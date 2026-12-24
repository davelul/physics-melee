#pragma once
// Menus, HUD, lobby, reward/shop screens. Norwegian text. Draws with raylib 2D on top of the 3D views.
#include <string>
#include "core/state.h"
#include "render/renderer.h"

#ifdef __EMSCRIPTEN__
inline constexpr bool WEB = true;    // rooms instead of addresses, no split screen, nothing to quit
#else
inline constexpr bool WEB = false;
#endif

struct Settings {
    float mouseSens = 1, bladeSens = 1; bool invertY = false; bool fullscreen = false; int quality = 2;
    float master = .8f, music = .6f, sfx = 1; float shake = 1; bool gore = true; std::string name = "Sverdmann"; std::string lastHost = "127.0.0.1";
    float uiScale = 1;   // .75 .. 1.3
    int style = 0;       // 0: a click cuts through the crosshair, 1: the mouse is always the blade
};
struct UiActions {   // filled by the UI, executed by the app
    enum App { NONE, START_SOLO, START_SPLIT, HOST_NET, JOIN_NET, TO_MENU, QUIT } app = NONE;
    std::vector<std::pair<int, MetaCommand>> meta;   // player slot, command
    bool settingsChanged = false;
    bool copyLink = false;                           // browser: put the invitation on the clipboard
    int sound = -1;                                  // Audio::ui kind: 0 hover, 1 click, 2 deny, 3 buy, 4 start
};
struct UiContext {
    enum Screen { MENU, GAME } screen = MENU;
    const GameState* st = nullptr;                   // null in the menu
    std::vector<ViewCam> views;                      // which player owns which viewport
    std::string netInfo, error;                      // lobby IP text / last error
    std::string room, wait, paste;                   // browser: room code of the game I host / what the menu is waiting for / text pasted this frame
    bool paused = false;
    float dt = 0;
    std::vector<std::string> lanGames;               // found on the local network: "name|address" or just the address
    std::vector<int> pads;                           // per view: gamepad index, -1 = mouse and keyboard. Empty: view 0 mouse, view 1 gamepad 0
    float ping = -1;                                 // ms, client only
};
class Ui {
public:
    Ui(); ~Ui();
    void update(const UiContext& c, Settings& s, UiActions& out);  // input handling + drawing in one (immediate mode)
    bool wantsMouse() const;       // true: show the cursor, the player does not control the blade
    bool paused() const;           // the pause sheet is open (a local game may stop the clock)
    void openPause();
    struct Impl; std::unique_ptr<Impl> im;
};
