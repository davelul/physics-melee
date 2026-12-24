#pragma once
// Fake states for looking at every screen without playing to it. Screens:
//  0 menu, 1 online, 2 settings, 3 help, 4 lobby, 5 fight, 6 fight badly hurt with boss, 7 reward, 8 shop, 9 game over, 10 victory,
//  11 pause, 12 bow, 13 down; add 100 for split screen. Returns false when there is no such screen.
#include "ui/ui.h"
constexpr int UI_DEBUG_SCREENS = 14;
bool uiDebugState(int n, GameState& st, UiContext& uc, float width, float height);
void uiDebugPage(Ui& ui, int n);        // opens the menu page / pause sheet that belongs to n; call once before update
void uiDebugEvents(int n, GameState& st, float t, float dt);   // sends events now and then so that stamps, hits and feeds show
