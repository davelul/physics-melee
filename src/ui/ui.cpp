#include "ui/ui.h"
struct Ui::Impl { bool mouse = true; };
Ui::Ui() : im(new Impl) {} Ui::~Ui() = default;
void Ui::update(const UiContext& c, Settings&, UiActions& out) {
    im->mouse = c.screen == UiContext::MENU;
    if (c.screen == UiContext::MENU) { DrawText("RØDSNITT - trykk ENTER", 40, 40, 40, BLACK); if (IsKeyPressed(KEY_ENTER)) out.app = UiActions::START_SOLO; return; }
    if (c.st) DrawText(TextFormat("Bolge %d  Fiender %d", c.st->run.wave, c.st->run.enemiesLeft), 20, 20, 24, BLACK);
    if (IsKeyPressed(KEY_ESCAPE)) out.app = UiActions::TO_MENU;
}
bool Ui::wantsMouse() const { return im->mouse; }
