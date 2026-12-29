#pragma once
// A television or monitor joined to the iPhone or iPad, by cable or AirPlay
// (external_display.mm). By itself iOS shows the phone's screen on it, in the
// phone's shape. An app that puts a window on the display's own scene has all
// of it instead; when that window goes, the mirroring is back.
#include <SDL3/SDL.h>

#include "requiem/display_out.h"

namespace rq::ios {

struct ExternalDisplay {
  int screen = 0;              // 0: none joined; else a new number every time one is
  void* scene = nullptr;       // its UIWindowScene, for SDL_PROP_WINDOW_CREATE_WINDOWSCENE_POINTER
  SDL_DisplayID display = 0;   // SDL's name for it (0: SDL doesn't know of it yet)
  EdgeInsets hidden;           // what a television cuts off, in the window's points
};

// Tells iOS that the game has something to show there. Once, with the app's own
// window. From iOS 27 on nothing is offered without it.
void offer_external_display(SDL_Window* window);

// What is joined now. Call on the main thread, after the events were read.
ExternalDisplay external_display();

// Opening a window makes it the one that has the keys; this gives them back to
// the app's own (hardware keyboards, controllers and typing a name).
void keep_keys(SDL_Window* window);

}  // namespace rq::ios
