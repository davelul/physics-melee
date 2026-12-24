#pragma once
// Menus, HUD, lobby, reward/shop screens. Norwegian text. Draws with raylib 2D on top of the 3D views.
#include <string>
#include "core/state.h"
#include "render/renderer.h"

struct Settings {
    float mouseSens = 1, bladeSens = 1; bool invertY = false; bool fullscreen = false; int quality = 2;
    float master = .8f, music = .6f, sfx = 1; float shake = 1; bool gore = true; std::string name = "Petter"; std::string lastHost = "127.0.0.1";
};
struct UiActions {   // filled by the UI, executed by the app
    enum App { NONE, START_SOLO, START_SPLIT, HOST_NET, JOIN_NET, TO_MENU, QUIT } app = NONE;
    std::vector<std::pair<int, MetaCommand>> meta;   // player slot, command
    bool settingsChanged = false;
    int sound = -1;                                  // Audio::ui kind
};
struct UiContext {
    enum Screen { MENU, GAME } screen = MENU;
    const GameState* st = nullptr;                   // null in the menu
    std::vector<ViewCam> views;                      // which player owns which viewport
    std::string netInfo, error;                      // lobby IP text / last error
    bool paused = false;
    float dt = 0;
};
class Ui {
public:
    Ui(); ~Ui();
    void update(const UiContext& c, Settings& s, UiActions& out);  // input handling + drawing in one (immediate mode)
    bool wantsMouse() const;       // true: show the cursor, the player does not control the blade
    struct Impl; std::unique_ptr<Impl> im;
};
