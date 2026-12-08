#pragma once
// What the iOS app asks UIKit for that SDL does not give (ios_device.mm):
// a foldable's hinge and where its fold divides the screen, and the folder
// the player's files are shared in.
#include <SDL3/SDL.h>

#include <string>

namespace rq::ios {

struct Fold {
  int status = 0;        // 0 unknown or no hinge, 1 closed, 2 part way open, 3 fully open (UIHingeStatus)
  float angle = 0;       // radians
  SDL_FRect band{};      // where the fold divides the window (points; w or h 0: none)
  bool operator==(const Fold& o) const {
    return status == o.status && band.x == o.band.x && band.y == o.band.y && band.w == o.band.w && band.h == o.band.h;
  }
};

// Starts watching the hinge (once) and returns what is known now.
Fold fold(SDL_Window* window);

// The app's Documents folder (where Files and Finder put shared files).
std::string documents_dir();

// Shows the system's document picker so the player can choose their disc
// dump: the .cue and its .bin files, selected together. A picked file can
// only be read while its security-scoped access is held, and a .cue's .bin
// files are only reachable when they were picked too, so the picked files
// are copied (cloned, on the same volume) into a folder of the app's own.
// Then `done` is called, on any thread, with the copied .cue; or with an
// empty path and why (an empty reason too when the player cancelled).
// Call on the main thread.
using DiscPicked = void (*)(void* user, const std::string& cue, const std::string& error);
void pick_disc(SDL_Window* window, DiscPicked done, void* user);

// Removes the copies pick_disc made, once the import is over.
void clear_picked_disc();

}  // namespace rq::ios
