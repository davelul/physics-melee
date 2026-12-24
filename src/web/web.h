#pragma once
// What the browser version needs from the page around it: mouse capture, storage, links. Only built with Emscripten.
#include <string>
#include "core/vec.h"

namespace web {
void init(const char* const* files, int count);     // listeners; `files` are kept in localStorage between visits
bool resize();                                      // fits the canvas to the page; true when the size changed
// The browser only captures the mouse on a click or key press, and Esc always lets it go again.
void wantMouse(bool on);
bool hasMouse();
Vector2 mouseDelta();                               // everything since the last call, without the system's acceleration if possible
void pollClicks();                                  // once per frame
bool clicked();                                     // left button went down since the last frame, even if it is up again already
void store(const std::string& file);                // copy a file that was just written to localStorage
void setPlaying(bool on);                           // ask before the tab is closed
void setFullscreen(bool on);
bool isFullscreen();
void copyLink(const std::string& room);             // the address of this page with the room in it
std::string pasted();                               // text the player pasted since the last call
std::string startRoom();                            // room from the link that was opened, empty after the first call
std::string startName();                            // name typed on the front page, may be empty
void progress(float at, float next, const char* what);   // the bar on the front page: 0..1 so far, how far this step may reach, its name. 1 = ready
double now();                                       // seconds
bool hidden();                                      // the tab is not visible: no frames are drawn
}  // namespace web
